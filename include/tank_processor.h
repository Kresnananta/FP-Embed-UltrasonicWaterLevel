#ifndef TANK_PROCESSOR_H
#define TANK_PROCESSOR_H

#include <esp_sleep.h>
#include <stddef.h>

#include "app_types.h"

/**
 * Menginisialisasi RTC Slow Memory jika cold boot dan menaikkan bootCount.
 */
void tankRtcInit(esp_sleep_wakeup_cause_t cause);

/**
 * Mengembalikan jumlah siklus/boot yang tersimpan di RTC Memory.
 */
uint32_t tankGetBootCount();

/**
 * Mengubah enum WaterLevelStatus menjadi string terbaca.
 */
const char *tankStatusToString(WaterLevelStatus status);

/**
 * Menghitung median filter, jarak sensor, tinggi air, persentase tandon,
 * dan status level dari kumpulan sampel ping HC-SR04.
 */
TankMeasurement tankComputeMeasurement(const UltrasonicSample *samples,
                                       size_t count,
                                       uint32_t cycleNumber,
                                       uint32_t activeMs,
                                       uint32_t lightSleepMs);

/**
 * Menyimpan hasil siklus ke ring-buffer RTC Slow Memory.
 */
void tankRecordHistory(const TankMeasurement &measurement);

/**
 * Mencetak laporan pengukuran siklus lengkap beserta durasi fase
 * (t_active, t_light_sleep, t_deep_sleep) dan riwayat RTC ke Serial.
 */
void tankPrintReport(const UltrasonicSample *samples,
                     size_t count,
                     const TankMeasurement &measurement,
                     uint32_t deepSleepSec);

#endif  // TANK_PROCESSOR_H
