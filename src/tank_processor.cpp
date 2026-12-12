#include "tank_processor.h"

#include <Arduino.h>

#include "config.h"

namespace {

RTC_DATA_ATTR RtcPersistState gRtcState = {};

void insertionSort(uint32_t *arr, size_t n) {
  for (size_t i = 1; i < n; ++i) {
    const uint32_t key = arr[i];
    size_t j = i;
    while (j > 0 && arr[j - 1] > key) {
      arr[j] = arr[j - 1];
      --j;
    }
    arr[j] = key;
  }
}

WaterLevelStatus classifyLevel(float percent) {
  if (percent <= LEVEL_EMPTY_PCT) {
    return WaterLevelStatus::KOSONG;
  }
  if (percent <= LEVEL_LOW_PCT) {
    return WaterLevelStatus::RENDAH;
  }
  if (percent >= LEVEL_FULL_PCT) {
    return WaterLevelStatus::PENUH;
  }
  return WaterLevelStatus::NORMAL;
}

}  // namespace

void tankRtcInit(esp_sleep_wakeup_cause_t cause) {
  // Reset struktur RTC saat power-on / reset bukan dari timer deep-sleep
  if (gRtcState.magic != RTC_STATE_MAGIC ||
      (cause == ESP_SLEEP_WAKEUP_UNDEFINED && gRtcState.bootCount == 0)) {
    gRtcState.magic = RTC_STATE_MAGIC;
    gRtcState.bootCount = 0;
    gRtcState.historyCount = 0;
    gRtcState.historyHead = 0;
  }
  gRtcState.bootCount += 1;
}

uint32_t tankGetBootCount() {
  return gRtcState.bootCount;
}

const char *tankStatusToString(WaterLevelStatus status) {
  switch (status) {
    case WaterLevelStatus::KOSONG:
      return "KOSONG";
    case WaterLevelStatus::RENDAH:
      return "RENDAH";
    case WaterLevelStatus::NORMAL:
      return "NORMAL";
    case WaterLevelStatus::PENUH:
      return "PENUH";
    case WaterLevelStatus::SENSOR_ERROR:
    default:
      return "ERROR";
  }
}

TankMeasurement tankComputeMeasurement(const UltrasonicSample *samples,
                                       size_t count,
                                       uint32_t cycleNumber,
                                       uint32_t activeMs,
                                       uint32_t lightSleepMs) {
  TankMeasurement result = {};
  result.cycleNumber = cycleNumber;
  result.activeMs = activeMs;
  result.lightSleepMs = lightSleepMs;
  result.status = WaterLevelStatus::SENSOR_ERROR;

  if (samples == nullptr || count == 0) {
    return result;
  }

  uint32_t validPulses[NUM_SAMPLES] = {};
  size_t validCount = 0;
  const size_t limit = (count < NUM_SAMPLES) ? count : NUM_SAMPLES;

  for (size_t i = 0; i < limit; ++i) {
    if (samples[i].valid && samples[i].pulseUs > 0) {
      validPulses[validCount++] = samples[i].pulseUs;
    }
  }

  result.validSamples = static_cast<uint8_t>(validCount);
  if (validCount == 0) {
    return result;
  }

  insertionSort(validPulses, validCount);

  uint32_t medianUs = 0;
  if ((validCount % 2U) == 1U) {
    medianUs = validPulses[validCount / 2U];
  } else {
    medianUs = (validPulses[(validCount / 2U) - 1U] + validPulses[validCount / 2U]) / 2U;
  }

  const float distanceCm = (static_cast<float>(medianUs) * SOUND_SPEED_CM_PER_US) / 2.0f;
  const float maxDistanceCm = SENSOR_OFFSET_CM + TANK_HEIGHT_CM;
  float waterHeightCm = maxDistanceCm - distanceCm;

  if (waterHeightCm < 0.0f) {
    waterHeightCm = 0.0f;
  } else if (waterHeightCm > TANK_HEIGHT_CM) {
    waterHeightCm = TANK_HEIGHT_CM;
  }

  const float waterPercent = (TANK_HEIGHT_CM > 0.0f)
                                 ? (waterHeightCm / TANK_HEIGHT_CM) * 100.0f
                                 : 0.0f;

  result.medianPulseUs = medianUs;
  result.distanceCm = distanceCm;
  result.waterHeightCm = waterHeightCm;
  result.waterPercent = waterPercent;
  result.status = classifyLevel(waterPercent);
  return result;
}

void tankRecordHistory(const TankMeasurement &measurement) {
  RtcHistoryEntry entry = {};
  entry.cycleNumber = measurement.cycleNumber;
  entry.waterHeightCm = measurement.waterHeightCm;
  entry.waterPercent = measurement.waterPercent;
  entry.status = measurement.status;

  gRtcState.history[gRtcState.historyHead] = entry;
  gRtcState.historyHead = (gRtcState.historyHead + 1U) % RTC_HISTORY_SIZE;
  if (gRtcState.historyCount < RTC_HISTORY_SIZE) {
    gRtcState.historyCount += 1U;
  }
}

void tankPrintReport(const UltrasonicSample *samples,
                     size_t count,
                     const TankMeasurement &measurement,
                     uint32_t deepSleepSec) {
  Serial.println(F("------------------------------------------------------------"));
  Serial.printf("[HASIL] Siklus #%lu | Sampel valid: %u/%u\n",
                static_cast<unsigned long>(measurement.cycleNumber),
                static_cast<unsigned>(measurement.validSamples),
                static_cast<unsigned>(count));

  if (samples != nullptr) {
    Serial.print(F("  Ping (us): "));
    for (size_t i = 0; i < count; ++i) {
      if (samples[i].valid) {
        Serial.printf("#%u=%lu ",
                      static_cast<unsigned>(samples[i].index + 1U),
                      static_cast<unsigned long>(samples[i].pulseUs));
      } else {
        Serial.printf("#%u=TIMEOUT ", static_cast<unsigned>(samples[i].index + 1U));
      }
    }
    Serial.println();
  }

  if (measurement.status == WaterLevelStatus::SENSOR_ERROR) {
    Serial.println(F("  Level Air: ERROR (semua ping gagal/timeout)"));
  } else {
    Serial.printf("  Median   : %lu us -> Jarak sensor: %.2f cm\n",
                  static_cast<unsigned long>(measurement.medianPulseUs),
                  measurement.distanceCm);
    Serial.printf("  Air Tandon: %.2f / %.1f cm (%.1f%%) | Status: %s\n",
                  measurement.waterHeightCm,
                  TANK_HEIGHT_CM,
                  measurement.waterPercent,
                  tankStatusToString(measurement.status));
  }

  Serial.printf("  Fase (untuk hitung baterai %.0f mAh):\n", BATTERY_CAPACITY_MAH);
  Serial.printf("    t_active      = %lu ms\n",
                static_cast<unsigned long>(measurement.activeMs));
  Serial.printf("    t_light_sleep = %lu ms (4 x %u ms antar-ping)\n",
                static_cast<unsigned long>(measurement.lightSleepMs),
                LIGHT_SLEEP_MS);
  Serial.printf("    t_deep_sleep  = %lu s\n",
                static_cast<unsigned long>(deepSleepSec));

  Serial.printf("  Riwayat RTC Memory (%u entri terakhir):\n",
                static_cast<unsigned>(gRtcState.historyCount));
  const uint8_t total = gRtcState.historyCount;
  const uint8_t startIdx = (total < RTC_HISTORY_SIZE)
                               ? 0U
                               : gRtcState.historyHead;
  for (uint8_t i = 0; i < total; ++i) {
    const uint8_t idx = (startIdx + i) % RTC_HISTORY_SIZE;
    const RtcHistoryEntry &h = gRtcState.history[idx];
    Serial.printf("    #%lu -> %.1f cm (%.1f%%) [%s]\n",
                  static_cast<unsigned long>(h.cycleNumber),
                  h.waterHeightCm,
                  h.waterPercent,
                  tankStatusToString(h.status));
  }
  Serial.println(F("------------------------------------------------------------"));
}
