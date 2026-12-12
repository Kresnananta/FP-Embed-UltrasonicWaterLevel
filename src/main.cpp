#include <Arduino.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "app_types.h"
#include "config.h"
#include "power_manager.h"
#include "tank_processor.h"
#include "ultrasonic_driver.h"

namespace {

AppContext gAppCtx = {};

const char *runModeToString(int mode) {
  switch (mode) {
    case RUN_MODE_DEMO_FAST:
      return "DEMO_FAST (60 ms light-sleep, 10 s deep-sleep)";
    case RUN_MODE_TEST_ACTIVE:
      return "TEST_ACTIVE (Uji arus fase Active)";
    case RUN_MODE_TEST_LIGHT:
      return "TEST_LIGHT (Uji arus fase Light-Sleep)";
    case RUN_MODE_TEST_DEEP:
      return "TEST_DEEP (Uji arus fase Deep-Sleep)";
    case RUN_MODE_NORMAL:
    default:
      return "NORMAL (60 ms light-sleep, 120 s deep-sleep)";
  }
}

/**
 * Task 1 (Prioritas 3): Akuisisi 5 sampel ultrasonik HC-SR04.
 * Meminta Light-Sleep 60 ms ke PowerManagerTask di antara tiap ping.
 */
void vUltrasonicTask(void *pvParameters) {
  (void)pvParameters;

  for (uint8_t i = 0; i < NUM_SAMPLES; ++i) {
    uint32_t pulseUs = 0;
    const bool valid = ultrasonicMeasurePulseUs(&pulseUs);

    UltrasonicSample sample = {};
    sample.index = i;
    sample.pulseUs = pulseUs;
    sample.valid = valid;

    xQueueSend(gAppCtx.sampleQueue, &sample, portMAX_DELAY);

    // Jeda wajib +-60 ms antar-ping memakai Light-Sleep (ping 1..4)
    if (static_cast<uint8_t>(i + 1U) < NUM_SAMPLES) {
      xEventGroupSetBits(gAppCtx.powerEvents, BIT_REQ_LIGHT_SLEEP);
      xEventGroupWaitBits(gAppCtx.powerEvents,
                          BIT_LIGHT_SLEEP_DONE,
                          pdTRUE,
                          pdTRUE,
                          portMAX_DELAY);
    }
  }

  vTaskDelete(nullptr);
}

/**
 * Task 2 (Prioritas 2): Mengumpulkan sampel dari Queue, menerapkan Median Filter,
 * memperbarui RTC Slow Memory, mencetak log, lalu memicu fase Deep-Sleep.
 */
void vProcessingLogTask(void *pvParameters) {
  (void)pvParameters;

  UltrasonicSample samples[NUM_SAMPLES] = {};
  for (uint8_t i = 0; i < NUM_SAMPLES; ++i) {
    xQueueReceive(gAppCtx.sampleQueue, &samples[i], portMAX_DELAY);
  }

  const int64_t nowUs = esp_timer_get_time();
  const uint64_t totalElapsedUs =
      (nowUs > gAppCtx.bootStartUs) ? static_cast<uint64_t>(nowUs - gAppCtx.bootStartUs) : 0ULL;
  const uint64_t lightSleepUs = gAppCtx.totalLightSleepUs;
  const uint64_t activeUs =
      (totalElapsedUs > lightSleepUs) ? (totalElapsedUs - lightSleepUs) : 0ULL;

  const uint32_t activeMs = static_cast<uint32_t>(activeUs / 1000ULL);
  const uint32_t lightSleepMs = static_cast<uint32_t>(lightSleepUs / 1000ULL);

  const TankMeasurement measurement = tankComputeMeasurement(
      samples, NUM_SAMPLES, tankGetBootCount(), activeMs, lightSleepMs);

  tankRecordHistory(measurement);
  tankPrintReport(samples, NUM_SAMPLES, measurement, gAppCtx.deepSleepSec);
  powerFlushSerial();

  xEventGroupSetBits(gAppCtx.powerEvents, BIT_CYCLE_DONE);
  vTaskDelete(nullptr);
}

/**
 * Task 3 (Prioritas 1): Pengelola daya terpusat untuk transisi Light-Sleep
 * antar-ping dan Deep-Sleep antar-siklus.
 */
void vPowerManagerTask(void *pvParameters) {
  (void)pvParameters;

  while (true) {
    const EventBits_t bits = xEventGroupWaitBits(
        gAppCtx.powerEvents,
        BIT_REQ_LIGHT_SLEEP | BIT_CYCLE_DONE,
        pdTRUE,
        pdFALSE,
        portMAX_DELAY);

    if ((bits & BIT_REQ_LIGHT_SLEEP) != 0U) {
      const uint32_t sleptUs = powerEnterLightSleepMs(LIGHT_SLEEP_MS);
      gAppCtx.totalLightSleepUs += static_cast<uint64_t>(sleptUs);
      xEventGroupSetBits(gAppCtx.powerEvents, BIT_LIGHT_SLEEP_DONE);
    }

    if ((bits & BIT_CYCLE_DONE) != 0U) {
      powerEnterDeepSleepSec(gAppCtx.deepSleepSec);
    }
  }
}

}  // namespace

void setup() {
  gAppCtx.bootStartUs = esp_timer_get_time();
  gAppCtx.totalLightSleepUs = 0;
  gAppCtx.deepSleepSec =
      (RUN_MODE == RUN_MODE_DEMO_FAST) ? DEEP_SLEEP_DEMO_SEC : DEEP_SLEEP_NORMAL_SEC;

  powerInit();

  Serial.begin(SERIAL_BAUD);
  delay(50);

  const esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
  tankRtcInit(wakeCause);

  Serial.println();
  Serial.println(F("============================================================"));
  Serial.println(F("  FP Sistem Tertanam - Node Level Air Tandon (HC-SR04)"));
#ifdef ESP_ARDUINO_VERSION_MAJOR
  Serial.printf("  Arduino-ESP32 Core: %d.%d.%d | FreeRTOS Multi-Task\n",
                ESP_ARDUINO_VERSION_MAJOR,
                ESP_ARDUINO_VERSION_MINOR,
                ESP_ARDUINO_VERSION_PATCH);
#endif
  Serial.printf("  Siklus/Boot #%lu | Wakeup: %s\n",
                static_cast<unsigned long>(tankGetBootCount()),
                powerWakeupCauseToString(wakeCause));
  Serial.printf("  Mode: %s\n", runModeToString(RUN_MODE));
  Serial.println(F("============================================================"));

  if (!ultrasonicInit()) {
    Serial.println(F("[FATAL] Gagal inisialisasi hardware timer ultrasonik!"));
    powerFlushSerial();
    esp_deep_sleep(static_cast<uint64_t>(gAppCtx.deepSleepSec) * 1000000ULL);
  }

  if (RUN_MODE >= RUN_MODE_TEST_ACTIVE) {
    powerRunCalibrationMode(RUN_MODE);
    return;
  }

  gAppCtx.sampleQueue = xQueueCreate(NUM_SAMPLES, sizeof(UltrasonicSample));
  gAppCtx.powerEvents = xEventGroupCreate();

  if (gAppCtx.sampleQueue == nullptr || gAppCtx.powerEvents == nullptr) {
    Serial.println(F("[FATAL] Gagal membuat Queue atau EventGroup FreeRTOS!"));
    powerEnterDeepSleepSec(gAppCtx.deepSleepSec);
    return;
  }

  const BaseType_t okPower = xTaskCreate(
      vPowerManagerTask, "PowerMgrTask", TASK_POWER_STACK, nullptr, TASK_POWER_PRIO, nullptr);
  const BaseType_t okProc = xTaskCreate(
      vProcessingLogTask, "ProcessLogTask", TASK_PROCESS_STACK, nullptr, TASK_PROCESS_PRIO, nullptr);
  const BaseType_t okUltra = xTaskCreate(
      vUltrasonicTask, "UltrasonicTask", TASK_ULTRASONIC_STACK, nullptr, TASK_ULTRASONIC_PRIO, nullptr);

  if (okPower != pdPASS || okProc != pdPASS || okUltra != pdPASS) {
    Serial.println(F("[FATAL] Gagal membuat FreeRTOS task!"));
    powerEnterDeepSleepSec(gAppCtx.deepSleepSec);
  }
}

void loop() {
  // Seluruh pekerjaan dijalankan oleh task FreeRTOS di atas.
  vTaskDelete(nullptr);
}
