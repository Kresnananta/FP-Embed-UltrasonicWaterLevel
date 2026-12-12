#ifndef CONFIG_H
#define CONFIG_H

// =============================================================================
// Mode Eksekusi (diatur lewat build_flags -DRUN_MODE=... di platformio.ini)
// =============================================================================
#define RUN_MODE_NORMAL      0
#define RUN_MODE_DEMO_FAST   1
#define RUN_MODE_TEST_ACTIVE 2
#define RUN_MODE_TEST_LIGHT  3
#define RUN_MODE_TEST_DEEP   4

#ifndef RUN_MODE
#define RUN_MODE RUN_MODE_NORMAL
#endif

// =============================================================================
// Pemetaan Pin ESP32 DevKit 30-pin <-> HC-SR04
// Rangkaian Voltage Divider ECHO (5V -> ~2.96V aman untuk GPIO 3.3V):
//   ECHO -> R1 (2.2 kOhm) -> GPIO 26 -> R2 (2.2 kOhm + 1 kOhm seri = 3.2 kOhm) -> GND
// =============================================================================
#define PIN_TRIG 25
#define PIN_ECHO 26

// =============================================================================
// Dimensi Fisik Tandon (ubah sesuai tandon/wadah uji saat demo)
// =============================================================================
#define TANK_HEIGHT_CM    100.0f  // Tinggi maksimum kolom air (dasar ke batas penuh)
#define SENSOR_OFFSET_CM  20.0f   // Jarak sensor HC-SR04 ke permukaan air saat PENUH (100%)

#define LEVEL_EMPTY_PCT   5.0f
#define LEVEL_LOW_PCT     25.0f
#define LEVEL_FULL_PCT    90.0f

// =============================================================================
// Parameter Pengukuran Ultrasonik HC-SR04
// =============================================================================
#define NUM_SAMPLES             5U
#define SOUND_SPEED_CM_PER_US   0.0343f
#define TRIG_PULSE_US           10U
#define ECHO_TIMEOUT_US         30000ULL       // 30 ms (~5 m maks)
#define ECHO_WAIT_FALLBACK_MS   50U            // Fallback timeout RTOS task notify
#define ECHO_MIN_VALID_US       116U           // ~2 cm (batas minimum HC-SR04)
#define ECHO_MAX_VALID_US       23500U         // ~403 cm (batas efektif HC-SR04)
#define ECHO_TIMEOUT_NOTIFY_VAL 0xFFFFFFFFUL

// =============================================================================
// Durasi Light-Sleep & Deep-Sleep
// =============================================================================
#define LIGHT_SLEEP_MS          60U     // Jeda wajib antar-ping HC-SR04
#define DEEP_SLEEP_NORMAL_SEC   120U    // 2 menit antar siklus ukur
#define DEEP_SLEEP_DEMO_SEC     10U     // 10 detik untuk demo cepat

// Durasi untuk mode uji arus tiap fase
#define TEST_ACTIVE_DURATION_MS 15000U
#define TEST_LIGHT_SLEEP_MS     15000U
#define TEST_DEEP_SLEEP_SEC     30U

// =============================================================================
// Konfigurasi FreeRTOS Task & Memori RTC
// =============================================================================
#define TASK_ULTRASONIC_STACK   3072U
#define TASK_PROCESS_STACK      4096U
#define TASK_POWER_STACK        3072U

#define TASK_ULTRASONIC_PRIO    3
#define TASK_PROCESS_PRIO       2
#define TASK_POWER_PRIO         1

#define RTC_HISTORY_SIZE        10U
#define RTC_STATE_MAGIC         0x54414E4BUL   // "TANK"

// =============================================================================
// Serial & Parameter Baterai
// =============================================================================
#define SERIAL_BAUD             115200U
#define BATTERY_CAPACITY_MAH    2000.0f

#endif  // CONFIG_H
