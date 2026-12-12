#ifndef ULTRASONIC_DRIVER_H
#define ULTRASONIC_DRIVER_H

#include <Arduino.h>

/**
 * Inisialisasi pin TRIG/ECHO, interrupt CHANGE pada ECHO, dan hardware timer
 * timeout (Arduino-ESP32 Core 3.x, 1 MHz = resolusi 1 us).
 */
bool ultrasonicInit();

/**
 * Melepaskan interrupt dan hardware timer serta memastikan TRIG LOW sebelum
 * masuk ke mode deep-sleep.
 */
void ultrasonicDeinit();

/**
 * Melakukan satu kali pengukuran ping HC-SR04 secara non-blocking
 * (menggunakan interrupt pin ECHO + xTaskNotifyWait + hardware timer timeout).
 *
 * @param outPulseUs Mengembalikan lebar pulsa ECHO dalam mikrodetik.
 * @return true jika pulsa valid berada pada rentang [ECHO_MIN_VALID_US, ECHO_MAX_VALID_US].
 */
bool ultrasonicMeasurePulseUs(uint32_t *outPulseUs);

#endif  // ULTRASONIC_DRIVER_H
