#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "config.h"

enum class WaterLevelStatus : uint8_t {
  SENSOR_ERROR = 0,
  KOSONG,
  RENDAH,
  NORMAL,
  PENUH
};

struct UltrasonicSample {
  uint8_t index;
  uint32_t pulseUs;
  bool valid;
};

struct TankMeasurement {
  uint32_t cycleNumber;
  uint32_t medianPulseUs;
  float distanceCm;
  float waterHeightCm;
  float waterPercent;
  uint8_t validSamples;
  WaterLevelStatus status;
  uint32_t activeMs;
  uint32_t lightSleepMs;
};

struct RtcHistoryEntry {
  uint32_t cycleNumber;
  float waterHeightCm;
  float waterPercent;
  WaterLevelStatus status;
};

struct RtcPersistState {
  uint32_t magic;
  uint32_t bootCount;
  uint8_t historyCount;
  uint8_t historyHead;
  RtcHistoryEntry history[RTC_HISTORY_SIZE];
};

// Event bits untuk sinkronisasi antar task di xPowerEventGroup
constexpr EventBits_t BIT_REQ_LIGHT_SLEEP  = (1U << 0);
constexpr EventBits_t BIT_LIGHT_SLEEP_DONE = (1U << 1);
constexpr EventBits_t BIT_CYCLE_DONE       = (1U << 2);

struct AppContext {
  QueueHandle_t sampleQueue;
  EventGroupHandle_t powerEvents;
  int64_t bootStartUs;
  volatile uint64_t totalLightSleepUs;
  uint32_t deepSleepSec;
};

#endif  // APP_TYPES_H
