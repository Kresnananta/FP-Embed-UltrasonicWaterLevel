#include "power_manager.h"

#include <Arduino.h>
#include <driver/uart.h>
#include <esp_bt.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "config.h"
#include "ultrasonic_driver.h"

void powerInit() {
  // Wi-Fi tidak diinisialisasi sama sekali; pastikan Bluetooth juga mati.
  if (esp_bt_controller_get_status() != ESP_BT_CONTROLLER_STATUS_IDLE) {
    btStop();
  }
}

void powerFlushSerial() {
  Serial.flush();
  uart_wait_tx_idle_polling(UART_NUM_0);
}

const char *powerWakeupCauseToString(esp_sleep_wakeup_cause_t cause) {
  switch (cause) {
    case ESP_SLEEP_WAKEUP_TIMER:
      return "RTC_TIMER (Bangun dari Deep-Sleep)";
    case ESP_SLEEP_WAKEUP_EXT0:
      return "EXT0";
    case ESP_SLEEP_WAKEUP_EXT1:
      return "EXT1";
    case ESP_SLEEP_WAKEUP_GPIO:
      return "GPIO";
    case ESP_SLEEP_WAKEUP_UART:
      return "UART";
    case ESP_SLEEP_WAKEUP_UNDEFINED:
    default:
      return "POWER_ON / RESET";
  }
}

uint32_t powerEnterLightSleepMs(uint32_t durationMs) {
  powerFlushSerial();

  const uint64_t durationUs = static_cast<uint64_t>(durationMs) * 1000ULL;
  esp_sleep_enable_timer_wakeup(durationUs);

  const int64_t tStartUs = esp_timer_get_time();
  esp_light_sleep_start();
  const int64_t tEndUs = esp_timer_get_time();

  return (tEndUs > tStartUs) ? static_cast<uint32_t>(tEndUs - tStartUs) : 0U;
}

void powerEnterDeepSleepSec(uint32_t durationSec) {
  ultrasonicDeinit();

  Serial.printf("[POWER] Masuk Deep-Sleep selama %lu detik...\n",
                static_cast<unsigned long>(durationSec));
  powerFlushSerial();

  const uint64_t durationUs = static_cast<uint64_t>(durationSec) * 1000000ULL;
  esp_sleep_enable_timer_wakeup(durationUs);
  esp_deep_sleep_start();
}

void powerRunCalibrationMode(int runMode) {
  if (runMode == RUN_MODE_TEST_ACTIVE) {
    Serial.println(F("\n[UJI ARUS] Mode ACTIVE kontinu (ukur I_active di multimeter)"));
    Serial.printf("[UJI ARUS] Menjalankan ping aktif berulang dalam blok %u ms (tanpa sleep)...\n",
                  TEST_ACTIVE_DURATION_MS);

    uint32_t blockIdx = 0;
    while (true) {
      ++blockIdx;
      const int64_t startUs = esp_timer_get_time();
      const int64_t windowUs = static_cast<int64_t>(TEST_ACTIVE_DURATION_MS) * 1000LL;
      uint32_t pings = 0;
      uint32_t lastValidUs = 0;

      while ((esp_timer_get_time() - startUs) < windowUs) {
        uint32_t pulseUs = 0;
        if (ultrasonicMeasurePulseUs(&pulseUs)) {
          lastValidUs = pulseUs;
        }
        ++pings;
        vTaskDelay(pdMS_TO_TICKS(LIGHT_SLEEP_MS));
      }

      Serial.printf("[UJI ARUS][ACTIVE #%lu] %lu ping dalam %u ms | pulse terakhir=%lu us\n",
                    static_cast<unsigned long>(blockIdx),
                    static_cast<unsigned long>(pings),
                    TEST_ACTIVE_DURATION_MS,
                    static_cast<unsigned long>(lastValidUs));
    }
  } else if (runMode == RUN_MODE_TEST_LIGHT) {
    Serial.println(F("\n[UJI ARUS] Mode LIGHT-SLEEP berulang (ukur I_light di multimeter)"));
    uint32_t count = 0;
    while (true) {
      ++count;
      Serial.printf("[UJI ARUS][LIGHT #%lu] Masuk Light-Sleep %u ms...\n",
                    static_cast<unsigned long>(count),
                    TEST_LIGHT_SLEEP_MS);
      const uint32_t actualUs = powerEnterLightSleepMs(TEST_LIGHT_SLEEP_MS);
      Serial.printf("[UJI ARUS][LIGHT #%lu] Bangun setelah %.2f ms\n",
                    static_cast<unsigned long>(count),
                    static_cast<double>(actualUs) / 1000.0);
      delay(50);
    }
  } else if (runMode == RUN_MODE_TEST_DEEP) {
    Serial.println(F("\n[UJI ARUS] Mode DEEP-SLEEP langsung (ukur I_deep di multimeter)"));
    powerEnterDeepSleepSec(TEST_DEEP_SLEEP_SEC);
  }
}
