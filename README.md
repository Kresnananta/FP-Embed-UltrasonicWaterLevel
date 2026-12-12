# Node Sensor Level Air Tandon Hemat Energi (ESP32 + FreeRTOS)

**Final Project Embedded System | Alternatif C: Level Air Tandon**
ESP32 DevKit 30-pin · Arduino-ESP32 **Core 3.3.9** (pioarduino) · HC-SR04 · FreeRTOS · Light-Sleep + Deep-Sleep

| No | Nama | NRP |
| :-: | :--- | :-: |
| 1 | Anak Agung Ngurah Agung Kresna Ananta | 5024241085 |
| 2 | Valian Tsaqif Hidayat | 5024241070 |

---

## 1. Ringkasan

Node sensor mengukur level air tandon dengan HC-SR04 secara periodik, lalu tidur sehemat mungkin di antara pengukuran. Kedua mode tidur **dipakai bersamaan**, masing-masing pada fase yang sesuai:

| Mode | Dipakai untuk | Durasi | Alasan |
| :--- | :--- | :--- | :--- |
| **Light-Sleep** | Jeda wajib antar-ping HC-SR04 (ping 1→5, 4 jeda) | 60 ms | Datasheet HC-SR04 butuh ≥60 ms agar gema ping sebelumnya hilang. Light-sleep menjaga RAM, stack, dan konteks task FreeRTOS, serta bangun <1 ms. Deep-sleep tidak masuk akal karena *cold boot* (~150–300 ms) lebih lama dari jeda itu sendiri. |
| **Deep-Sleep** | Jeda antar siklus ukur | 120 s (normal) / 10 s (demo) | Level tandon berubah lambat. Biaya boot ulang kecil dibanding penghematan arus. Data (bootCount, riwayat 10 pengukuran) disimpan di RTC Slow Memory (`RTC_DATA_ATTR`). |

Alur satu siklus:

```mermaid
flowchart TD
    A["Wakeup (Power-on / RTC Timer)"] --> B["Init, Radio OFF, baca RTC Memory"]
    B --> C["Buat Queue, EventGroup, 3 Task"]
    C --> D["Ping HC-SR04 (ISR ECHO + HW Timer)"]
    D --> E["Kirim sampel ke Queue"]
    E --> F{"Ping ke-5?"}
    F -- "Belum" --> G["Light-Sleep 60 ms"] --> D
    F -- "Sudah" --> H["Median filter, hitung level, simpan RTC, cetak log"]
    H --> I["Deep-Sleep 120 s"] -.-> A
```

---

## 2. Perangkat Keras

### 2.1 Wiring

| HC-SR04 | ESP32 DevKit 30-pin | Keterangan |
| :--- | :--- | :--- |
| `VCC` | `VIN` (5V) | HC-SR04 butuh 5V |
| `GND` | `GND` | |
| `TRIG` | `GPIO 25` | Pulsa 10 µs |
| `ECHO` | `GPIO 26` via voltage divider | Sinyal 5V → ~2,96V |

Voltage divider `ECHO` (GPIO ESP32 tidak toleran 5V):

```text
ECHO ──[ 2,2 kΩ ]──┬──► GPIO 26
                   │
              [ 2,2 kΩ ]
                   │
              [ 1 kΩ ]   (2,2k + 1k seri = 3,2 kΩ)
                   │
                  GND

Vout = 5 V × 3,2 / (2,2 + 3,2) ≈ 2,96 V
```

Foto rangkaian (ESP32 DevKit, HC-SR04, voltage divider di breadboard, catu daya dari USB-to-TTL):

![Rangkaian](assets/rangkaian.jpg)

### 2.2 Konfigurasi Tandon ([config.h](include/config.h))

| Parameter | Nilai | Arti |
| :--- | :--- | :--- |
| `TANK_HEIGHT_CM` | 100 cm | Tinggi kolom air maksimum |
| `SENSOR_OFFSET_CM` | 20 cm | Jarak sensor ke permukaan air saat penuh |
| Jangkauan jarak sensor | 20 – 120 cm | Di luar rentang ini nilai dijepit (clamp) ke 0–100% |

Rumus: `tinggi_air = (OFFSET + TINGGI) − jarak_sensor`, `persen = tinggi_air / TINGGI × 100`.

Status: `KOSONG` ≤5%, `RENDAH` ≤25%, `NORMAL`, `PENUH` ≥90%.

---

## 3. Arsitektur Perangkat Lunak

### 3.1 Struktur File

| File | Fungsi |
| :--- | :--- |
| [platformio.ini](platformio.ini) | Platform pioarduino 55.03.39 (Arduino-ESP32 3.3.9), 5 environment |
| [include/config.h](include/config.h) | Pin, dimensi tandon, durasi sleep, prioritas/stack task |
| [include/app_types.h](include/app_types.h) | Struct data, event bits, enum status |
| [src/ultrasonic_driver.cpp](src/ultrasonic_driver.cpp) | Driver HC-SR04 non-blocking (ISR + hardware timer) |
| [src/tank_processor.cpp](src/tank_processor.cpp) | Median filter, hitung level, RTC history, cetak laporan |
| [src/power_manager.cpp](src/power_manager.cpp) | Light/Deep-sleep, flush UART, mode uji arus |
| [src/main.cpp](src/main.cpp) | Inisialisasi dan 3 task FreeRTOS |

### 3.2 Komponen FreeRTOS

| Komponen | Prioritas | Peran |
| :--- | :--- | :--- |
| `vUltrasonicTask` | 3 | Ambil 5 ping, kirim ke queue, minta light-sleep di antara ping |
| `vProcessingLogTask` | 2 | Median filter, hitung level, simpan RTC, cetak log, picu deep-sleep |
| `vPowerManagerTask` | 1 | Satu-satunya pemanggil `esp_light_sleep_start()` dan `esp_deep_sleep_start()` |
| `xSampleQueue` | – | Mengirim `UltrasonicSample` antar task |
| `xPowerEventGroup` | – | `BIT_REQ_LIGHT_SLEEP`, `BIT_LIGHT_SLEEP_DONE`, `BIT_CYCLE_DONE` |

### 3.3 Driver HC-SR04 (Interrupt + Timer)

- ISR `CHANGE` pada ECHO (`IRAM_ATTR`) mengukur lebar pulsa dengan `esp_timer_get_time()` dan memberi tahu task lewat `xTaskNotifyFromISR()`. Tidak memakai `pulseIn()` yang memblokir CPU.
- Hardware timer Core 3.x (`timerBegin(1000000)`, `timerAlarm`) berfungsi sebagai watchdog timeout 30 ms. Timer hanya di-start/stop dari konteks task, karena API GPTimer tidak aman dipanggil dari ISR.
- Median dari sampel valid dipakai agar tahan terhadap ping gagal/noise.

---

## 4. Build dan Cara Pakai

| Environment | Fungsi | Perintah |
| :--- | :--- | :--- |
| `esp32dev` | Normal (deep-sleep 120 s) | `pio run -e esp32dev -t upload -t monitor` |
| `esp32dev_demo` | Demo (deep-sleep 10 s) | `pio run -e esp32dev_demo -t upload -t monitor` |
| `esp32dev_test_active` | Uji arus fase Active | `pio run -e esp32dev_test_active -t upload` |
| `esp32dev_test_light` | Uji arus fase Light-Sleep | `pio run -e esp32dev_test_light -t upload` |
| `esp32dev_test_deep` | Uji arus fase Deep-Sleep | `pio run -e esp32dev_test_deep -t upload` |

Build: seluruh 5 environment sukses dikompilasi tanpa error/warning (`-Wall -Wextra`), `framework-arduinoespressif32 @ 3.3.9`.

---

## 5. Hasil Pengujian Akurasi Jarak

Metode: tanpa tandon/air asli, sebuah objek (tas) diletakkan pada jarak tertentu di depan sensor yang diukur dengan penggaris 20 cm/meteran sebagai simulasi permukaan air.

![Setup uji jarak](assets/test_jarak.jpg)
 Mode `esp32dev_demo`, konfigurasi tandon default (offset 20 cm, tinggi 100 cm).

| Jarak penggaris (cm) | Ping valid (µs) | Median (µs) | Jarak ESP32 (cm) | Error (cm) | Error (%) | Tinggi air (cm) | Level | Status |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 10 | 434, 442, 442 | 442 | 7,58 | −2,42 | 24,2 | 100,00 (clamp) | 100,0% | PENUH |
| 30 | 1664, 1697, 1672 | 1672 | 28,67 | −1,33 | 4,4 | 91,33 | 91,3% | PENUH |
| 60 | 3444, 3399, 3426 | 3426 | 58,76 | −1,24 | 2,1 | 61,24 | 61,2% | NORMAL |
| 80 | 4572, 4628, 4577 | 4577 | 78,50 | −1,50 | 1,9 | 41,50 | 41,5% | NORMAL |
| 100 | 5832, 5765, 5864 | 5832 | 100,02 | +0,02 | 0,0 | 19,98 | 20,0% | RENDAH |
| 120 | 7044, 6976, 6977 | 6977 | 119,66 | −0,34 | 0,3 | 0,34 | 0,3% | KOSONG |

Bukti log Serial Monitor:

| 10 cm | 30 cm |
| :---: | :---: |
| ![10 cm](assets/10cm.png) | ![30 cm](assets/30cm.png) |

| 60 cm | 80 cm |
| :---: | :---: |
| ![60 cm](assets/60cm.png) | ![80 cm](assets/80cm.png) |

| 100 cm | 120 cm |
| :---: | :---: |
| ![100 cm](assets/100cm.png) | ![120 cm](assets/120cm.png) |

**Analisis:**
- Error mayoritas −1 s/d −2,5 cm (pembacaan lebih pendek dari penggaris). Penyebab yang mungkin: titik nol penggaris tidak tepat di muka transduser, kecepatan suara diasumsikan 343 m/s (20 °C), dan pada jarak 10 cm objek berada dekat batas minimum HC-SR04 (2–4 cm) sehingga error relatifnya besar.
- Pada 10 cm, jarak sensor (7,58 cm) lebih kecil dari offset tandon (20 cm), jadi level dijepit di 100%. Ini perilaku yang benar untuk kondisi tandon meluap/penuh.
- Level turun konsisten saat objek menjauh: 100% → 91,3% → 61,2% → 41,5% → 20,0% → 0,3%. Ini benar karena sensor dipasang di atas tandon menghadap ke bawah.
- Setiap siklus hanya 3 dari 5 ping valid (ping #1 dan #2 selalu `TIMEOUT`); median dari 3 ping valid tetap stabil (selisih antar ping valid <1,5%). Lihat catatan di bagian 8.

### Bukti RTC Memory (data bertahan melewati Deep-Sleep)

Riwayat pengukuran terus bertambah dari siklus #5 sampai #21 tanpa hilang walau CPU di-reset tiap deep-sleep (`#1…#21`, ring buffer 10 entri terakhir). Terlihat pada log di atas, mis. log 120 cm menampilkan entri `#12…#21`.

---

## 6. Pengukuran Arus Tiap Fase

Metode: sumber 5V dari USB-to-TTL, multimeter ZOYI ZT102A mode **DC A** dipasang seri pada jalur `5V → VIN` (USB ke ESP32 dicabut). Firmware uji: `esp32dev_test_active`, `_light`, `_deep`.

| Fase | Arus terukur | Catatan |
| :--- | :---: | :--- |
| Active (CPU + sensor ping) | **55 mA** (0,055 A) | `esp32dev_test_active` |
| Light-Sleep | **14 mA** (0,014 A) | `esp32dev_test_light` |
| Deep-Sleep | **10 mA** (0,010 A) | `esp32dev_test_deep` |
| Deep-Sleep, VCC HC-SR04 dicabut | ≈ 10 mA | selisih sensor kecil (<1–2 mA, di bawah resolusi multimeter) |

| Active (0,055 A) | Light-Sleep (0,014 A) | Deep-Sleep (0,010 A) |
| :---: | :---: | :---: |
| ![Active](assets/active.jpg) | ![Light](assets/light.jpg) | ![Deep](assets/deep.jpg) |

Setup: probe merah multimeter ke `5V` USB-to-TTL, probe hitam ke `VIN` ESP32 (seri), GND dihubungkan langsung; multimeter ZOYI ZT102A pada mode DC A, laptop hanya sebagai sumber 5V lewat USB-to-TTL.

**Analisis:** arus deep-sleep 10 mA **bukan** arus chip ESP32 (~10 µA), melainkan arus diam komponen DevKit: regulator AMS1117 (~5 mA), LED power (~3–5 mA), dan IC USB-UART. Karena itu penghematan ke bawah dibatasi oleh hardware board, bukan firmware. Pelajaran yang jelas dari data: arus turun 55 → 14 → 10 mA, membuktikan kedua mode tidur bekerja.

---

## 7. Estimasi Umur Baterai 2000 mAh

Durasi fase diambil dari log Serial Monitor (mode demo; `t_active` rata-rata dari 6 siklus: 145, 149, 154, 157, 161, 165 ms → **≈155 ms**):

| Fase | Durasi | Arus |
| :--- | :---: | :---: |
| Active | 0,155 s | 55 mA |
| Light-Sleep (4 × 60 ms) | 0,240 s | 14 mA |
| Deep-Sleep | 120 s | 10 mA |

$$T_{cycle} = 0{,}155 + 0{,}240 + 120 = 120{,}395\ \text{s}$$

$$I_{avg} = \frac{55\cdot0{,}155 + 14\cdot0{,}240 + 10\cdot120}{120{,}395} = \frac{1211{,}89}{120{,}395} \approx 10{,}07\ \text{mA}$$

| Skenario | Umur (ideal, 100%) | Umur (realistis, η = 85%) |
| :--- | :---: | :---: |
| **Dengan sleep (normal, 120 s)** | 2000 / 10,07 ≈ **199 jam (8,3 hari)** | ≈ **169 jam (7,0 hari)** |
| Tanpa sleep (selalu Active) | 2000 / 55 ≈ 36,4 jam (1,5 hari) | ≈ 30,9 jam (1,3 hari) |
| Hanya light-sleep (tanpa deep) | 2000 / 14 ≈ 143 jam (6,0 hari) | ≈ 121 jam (5,1 hari) |

Penghematan dibanding tanpa sleep: **±5,5×**. Estimasi ini belum memperhitungkan efisiensi regulator pada tegangan baterai riil dan self-discharge baterai.

**Potensi optimasi:** ganti regulator ke LDO quiescent rendah (MCP1700/HT7333), lepas LED power, atau pakai modul ESP32 polos, dan putus VCC HC-SR04 dengan MOSFET saat tidur. Deep-sleep bisa turun ke orde <0,1 mA sehingga umur baterai menjadi berbulan-bulan.

---

## 8. Keterbatasan dan Catatan

- Ping #1 dan #2 selalu `TIMEOUT` pada setiap siklus (3 dari 5 sampel valid). Sistem tetap akurat berkat median, tetapi penyebab pastinya belum dianalisis (dugaan: sensor/ECHO belum stabil sesaat setelah boot atau pulsa ping pertama terlewat). **[ISI: hasil investigasi bila ada]**
- Pengujian memakai objek padat (tas), bukan air sungguhan (permukaan air tenang memantulkan ultrasonik serupa, tetapi gelombang/uap/busa pada tandon asli bisa menambah noise).
- Pengukuran arus memakai multimeter dengan resolusi terbatas; arus rata-rata dihitung dari 3 titik ukur, bukan integrasi arus terhadap waktu.
- Kecepatan suara dianggap konstan (343 m/s); tanpa kompensasi suhu.
- Wi-Fi/Bluetooth dimatikan; data hanya tersedia lewat Serial dan RTC Memory (tidak dikirim ke jaringan).

---

## 9. Kesimpulan

Node berhasil mengukur level air tandon dengan HC-SR04 non-blocking berbasis ISR + hardware timer, diorkestrasi oleh 3 task FreeRTOS, dan hemat energi dengan Light-Sleep (60 ms antar-ping) serta Deep-Sleep (120 s antar-siklus). Akurasi jarak berada dalam ±1,5 cm pada 30–120 cm, dan riwayat data bertahan melewati deep-sleep lewat RTC Memory. Dengan arus rata-rata ≈10 mA, baterai 2000 mAh diperkirakan bertahan ≈7–8 hari, ±5,5× lebih lama dibanding tanpa sleep. Batas utama penghematan ada di hardware DevKit, bukan di firmware.
