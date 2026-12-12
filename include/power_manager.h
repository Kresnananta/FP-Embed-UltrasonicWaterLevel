#ifndef POWER_MANAGER_H
#define POWER_MANAGER_H

#include <esp_sleep.h>
#include <stdint.h>

/**
 * Memastikan radio Bluetooth/Wi-Fi tidak aktif sejak awal boot untuk
 * menghemat konsumsi arus.
 */
void powerInit();

/**
 * Menunggu seluruh buffer TX Serial (UART0) terkirim sebelum CPU tidur.
 */
void powerFlushSerial();

/**
 * Mengubah penyebab wakeup ESP32 menjadi deskripsi teks.
 */
const char *powerWakeupCauseToString(esp_sleep_wakeup_cause_t cause);

/**
 * Menempatkan ESP32 ke mode Light-Sleep selama durationMs milidetik
 * dengan wakeup RTC timer. RAM dan konteks task FreeRTOS tetap terjaga.
 *
 * @return Durasi tidur aktual dalam mikrodetik.
 */
uint32_t powerEnterLightSleepMs(uint32_t durationMs);

/**
 * Membersihkan periferal sensor dan menempatkan ESP32 ke mode Deep-Sleep
 * selama durationSec detik. Fungsi ini tidak kembali (reboot saat bangun).
 */
void powerEnterDeepSleepSec(uint32_t durationSec);

/**
 * Menjalankan mode uji/kalibrasi arus untuk fase Active, Light-Sleep,
 * atau Deep-Sleep (RUN_MODE 2, 3, atau 4).
 */
void powerRunCalibrationMode(int runMode);

#endif  // POWER_MANAGER_H
