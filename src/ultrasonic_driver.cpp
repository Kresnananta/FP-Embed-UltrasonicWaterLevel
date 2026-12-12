#include "ultrasonic_driver.h"

#include <driver/gpio.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "config.h"

namespace {

portMUX_TYPE gEchoMux = portMUX_INITIALIZER_UNLOCKED;
hw_timer_t *gTimeoutTimer = nullptr;

volatile bool gMeasuring = false;
volatile bool gEchoHighSeen = false;
volatile int64_t gEchoRiseUs = 0;
volatile TaskHandle_t gWaitingTask = nullptr;

/**
 * ISR pin ECHO (IRAM-safe).
 * Tidak memanggil API timerStop/timerStart Core 3.x dari dalam ISR karena
 * driver GPTimer tidak aman dipanggil langsung dari konteks ISR.
 */
void IRAM_ATTR onEchoChange() {
  const int64_t nowUs = esp_timer_get_time();
  const int level = gpio_get_level(static_cast<gpio_num_t>(PIN_ECHO));

  TaskHandle_t taskToNotify = nullptr;
  uint32_t pulseUs = 0;
  bool shouldNotify = false;

  portENTER_CRITICAL_ISR(&gEchoMux);
  if (gMeasuring) {
    if (level == 1) {
      gEchoRiseUs = nowUs;
      gEchoHighSeen = true;
    } else if (gEchoHighSeen) {
      const int64_t diff = nowUs - gEchoRiseUs;
      pulseUs = (diff > 0) ? static_cast<uint32_t>(diff) : 0U;
      gMeasuring = false;
      gEchoHighSeen = false;
      taskToNotify = const_cast<TaskHandle_t>(gWaitingTask);
      gWaitingTask = nullptr;
      shouldNotify = (taskToNotify != nullptr);
    }
  }
  portEXIT_CRITICAL_ISR(&gEchoMux);

  if (shouldNotify) {
    BaseType_t higherWoken = pdFALSE;
    xTaskNotifyFromISR(taskToNotify, pulseUs, eSetValueWithOverwrite, &higherWoken);
    if (higherWoken == pdTRUE) {
      portYIELD_FROM_ISR();
    }
  }
}

/**
 * ISR Hardware Timer watchdog timeout (30 ms).
 */
void IRAM_ATTR onEchoTimeout() {
  TaskHandle_t taskToNotify = nullptr;

  portENTER_CRITICAL_ISR(&gEchoMux);
  if (gMeasuring) {
    gMeasuring = false;
    gEchoHighSeen = false;
    taskToNotify = const_cast<TaskHandle_t>(gWaitingTask);
    gWaitingTask = nullptr;
  }
  portEXIT_CRITICAL_ISR(&gEchoMux);

  if (taskToNotify != nullptr) {
    BaseType_t higherWoken = pdFALSE;
    xTaskNotifyFromISR(
        taskToNotify, ECHO_TIMEOUT_NOTIFY_VAL, eSetValueWithOverwrite, &higherWoken);
    if (higherWoken == pdTRUE) {
      portYIELD_FROM_ISR();
    }
  }
}

}  // namespace

bool ultrasonicInit() {
  pinMode(PIN_TRIG, OUTPUT);
  digitalWrite(PIN_TRIG, LOW);
  pinMode(PIN_ECHO, INPUT);

  if (gTimeoutTimer == nullptr) {
    // Arduino-ESP32 Core 3.x: frekuensi 1 MHz -> 1 tick = 1 us
    gTimeoutTimer = timerBegin(1000000);
    if (gTimeoutTimer == nullptr) {
      return false;
    }
    timerAttachInterrupt(gTimeoutTimer, &onEchoTimeout);
    timerStop(gTimeoutTimer);
  }

  attachInterrupt(digitalPinToInterrupt(PIN_ECHO), &onEchoChange, CHANGE);
  return true;
}

void ultrasonicDeinit() {
  detachInterrupt(digitalPinToInterrupt(PIN_ECHO));

  portENTER_CRITICAL(&gEchoMux);
  gMeasuring = false;
  gEchoHighSeen = false;
  gWaitingTask = nullptr;
  portEXIT_CRITICAL(&gEchoMux);

  if (gTimeoutTimer != nullptr) {
    timerStop(gTimeoutTimer);
    timerEnd(gTimeoutTimer);
    gTimeoutTimer = nullptr;
  }

  digitalWrite(PIN_TRIG, LOW);
}

bool ultrasonicMeasurePulseUs(uint32_t *outPulseUs) {
  if (outPulseUs == nullptr || gTimeoutTimer == nullptr) {
    return false;
  }

  *outPulseUs = 0;

  // Bersihkan notifikasi sisa sebelum memulai pengukuran baru
  ulTaskNotifyValueClear(nullptr, UINT32_MAX);

  portENTER_CRITICAL(&gEchoMux);
  gWaitingTask = xTaskGetCurrentTaskHandle();
  gEchoRiseUs = 0;
  gEchoHighSeen = false;
  gMeasuring = true;
  portEXIT_CRITICAL(&gEchoMux);

  // Arm hardware timer watchdog di konteks task (aman untuk GPTimer Core 3.x)
  timerWrite(gTimeoutTimer, 0);
  timerAlarm(gTimeoutTimer, ECHO_TIMEOUT_US, false, 0);
  timerStart(gTimeoutTimer);

  // Pulsa trigger HC-SR04: LOW 2 us -> HIGH 10 us -> LOW
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(TRIG_PULSE_US);
  digitalWrite(PIN_TRIG, LOW);

  uint32_t notifyVal = ECHO_TIMEOUT_NOTIFY_VAL;
  const BaseType_t received = xTaskNotifyWait(
      0, UINT32_MAX, &notifyVal, pdMS_TO_TICKS(ECHO_WAIT_FALLBACK_MS));

  // Hentikan watchdog timer dan bersihkan state pengukuran di konteks task
  timerStop(gTimeoutTimer);

  portENTER_CRITICAL(&gEchoMux);
  gMeasuring = false;
  gEchoHighSeen = false;
  gWaitingTask = nullptr;
  portEXIT_CRITICAL(&gEchoMux);

  if (received != pdTRUE || notifyVal == ECHO_TIMEOUT_NOTIFY_VAL) {
    return false;
  }

  *outPulseUs = notifyVal;
  return (notifyVal >= ECHO_MIN_VALID_US && notifyVal <= ECHO_MAX_VALID_US);
}
