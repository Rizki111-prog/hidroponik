# Skema Rangkaian — IoT Hidroponik ESP32

Diagram vektor visual tersedia di:
- Modul 1 (DHT22 + LCD 1602 I2C): [skema-rangkaian.svg](./skema-rangkaian.svg)
- Modul 2 (Relay 4-Channel `SRD-05VDC-SL-C`): [skema-relay-4ch.svg](./skema-relay-4ch.svg)
- Modul 3 (Sensor pH Air `PH-4502C`): [skema-ph-4502c.svg](./skema-ph-4502c.svg)
- Modul 4 (Sensor Level Air Ultrasonik `HC-SR04`): [skema-hc-sr04.svg](./skema-hc-sr04.svg)
- Modul 5 (Sensor TDS / EC `TDS Meter V1.0`): [skema-tds-v1.svg](./skema-tds-v1.svg)
- Modul 6 (Sensor Suhu Air `DS18B20`): [skema-ds18b20.svg](./skema-ds18b20.svg)
- Modul 7 (Buzzer 12mm 5V): [skema-buzzer.svg](./skema-buzzer.svg)

## 1. Daftar Komponen (Modul 1–7)

| Komponen | Keterangan |
|---|---|
| ESP32 DevKit V1 (30-pin) | Mikrokontroler utama + USB Serial bridge |
| Sensor DHT22 / AM2302 | Sensor suhu & kelembapan udara |
| LCD 1602 + Backpack I2C | Layar 16×2 karakter dengan expander PCF8574 (`0x27` / `0x3F`) |
| Modul Relay 4-Channel `SRD-05VDC-SL-C` | Aktuator 4-channel (umumnya Active-LOW + optocoupler) |
| Modul pH Meter `PH-4502C` + Probe BNC | Sensor pH air nutrisi hidroponik |
| Sensor Ultrasonik `HC-SR04` | Sensor jarak / level air tandon nutrisi |
| Buzzer 12mm `5V` + Transistor NPN (`2N2222`/`BC547`) + `R 1kΩ` | Indikator suara saat perangkat hidup & tiap relay aktif (nada berbeda tiap kasus) |
| Resistor `1kΩ` + `2kΩ` *(atau `10kΩ` + `20kΩ`)* | Pembagi tegangan `5V → 3.3V` untuk `ECHO` HC-SR04 (wajib) & `PO` PH-4502C |
| Adaptor eksternal `5V 2A` *(sangat disarankan)* | Suplai daya koil relay (`JD-VCC`) & LCD agar ESP32 tidak *brownout* |
| Resistor `10kΩ` *(jika DHT22 4-pin)* | Pull-up antara `VCC` dan `DATA` |
| Logic Level Shifter 3.3V↔5V *(opsional, disarankan)* | Pengaman jalur `SDA`/`SCL` antara ESP32 (3.3V) dan backpack LCD (5V) |
| Kabel jumper secukupnya | Male-to-Female / Female-to-Female sesuai board |

---

## 2. Tabel Koneksi Pin (Wiring Table)

### A. LCD 1602 + Backpack I2C → ESP32

| Pin LCD I2C | Pin ESP32 | Warna Kabel (Skema) | Keterangan |
|---|---|---|---|
| `GND` | `GND` | Abu-abu / Hitam | Ground bersama |
| `VCC` | `VIN` / `5V` | Merah | Sumber 5V agar kontras & backlight LCD terang |
| `SDA` | `GPIO21` | Biru muda | Data I2C default ESP32 |
| `SCL` | `GPIO22` | Kuning | Clock I2C default ESP32 |

### B. DHT22 / AM2302 → ESP32

| Pin DHT22 (Modul 3-Pin) | Pin DHT22 (4-Pin Polos) | Pin ESP32 | Warna Kabel (Skema) | Keterangan |
|---|---|---|---|---|
| `VCC` / `+` | Pin 1 (`VCC`) | `3V3` | Oranye | Daya aman 3.3V |
| `DATA` / `OUT` | Pin 2 (`DATA`) | `GPIO4` | Hijau | Sinyal data digital (1-wire khusus DHT) |
| *(tidak ada)* | Pin 3 (`NC`) | — | — | Dikosongkan |
| `GND` / `-` | Pin 4 (`GND`) | `GND` | Abu-abu / Hitam | Ground bersama |

> **Khusus DHT22 4-pin polos (tanpa PCB modul):** wajib tambahkan **resistor pull-up `10kΩ`** antara pin `VCC (3.3V)` dan pin `DATA`. Jika memakai modul PCB 3-pin, biasanya resistor pull-up sudah terpasang di PCB.

### C. Modul Relay 4-Channel (`SRD-05VDC-SL-C`) → ESP32

| Pin Modul Relay | Pin ESP32 / Daya | Keterangan |
|---|---|---|
| `IN1` | `GPIO25` | CH1 — Pompa Nutrisi |
| `IN2` | `GPIO26` | CH2 — Pompa Sirkulasi |
| `IN3` | `GPIO27` | CH3 — Grow Light |
| `IN4` | `GPIO18` | CH4 — Kipas / Exhaust |
| `VCC` (header kontrol) | `3V3` *(atau `VIN` 5V)* | Daya sisi LED optocoupler |
| `JD-VCC` *(lepas jumper)* | `+5V` Adaptor eksternal 5V 2A | Daya koil 4 relay (~320mA saat semua ON) |
| `GND` (header daya) | `GND` Adaptor eksternal 5V 2A | Ground daya koil relay |

> **Penting tentang `JD-VCC` & Daya Relay 4-Channel:**
> - **Opsi 1 — Isolasi Penuh (Paling Aman, Disarankan):** Lepas jumper `JD-VCC ↔ VCC`. Hubungkan adaptor eksternal **5V 2A** ke `JD-VCC (+)` dan `GND (-)` di dekat header jumper. Hubungkan `VCC` (header kontrol) ke `3V3` ESP32 dan `IN1–IN4` ke `GPIO25, 26, 27, 18`. *(Karena terisolasi optocoupler, ESP32 aman dari lonjakan balik koil relay dan tidak akan brownout.)*
> - **Opsi 2 — Satu Sumber 5V 2A Bersama:** Biarkan jumper `JD-VCC ↔ VCC` terpasang, suplai `5V 2A` ke `VCC` relay dan `VIN` ESP32, lalu gabungkan `GND`. **Jangan** mengandalkan port USB laptop biasa jika ke-4 relay akan dinyalakan bersamaan karena arus total (ESP32 WiFi + LCD + 4 relay ≈ 700mA+) dapat memicu *brownout*/restart.
> - **Active-LOW vs Active-HIGH:** Modul biru `SRD-05VDC-SL-C` umumnya **Active-LOW** (`RELAY_ACTIVE_LOW = true` di `include/config.h`). Jika saat diuji logika ON/OFF terbalik, ubah `RELAY_ACTIVE_LOW` menjadi `false`.
> - **Keselamatan AC 220V:** Lakukan pengujian awal menggunakan LED indikator relay saja (tanpa menghubungkan pompa/lampu 220V AC ke terminal `NO`/`COM`/`NC`).

### D. Modul Sensor pH Air (`PH-4502C`) → ESP32

| Pin PH-4502C | Pin ESP32 / Rangkaian | Keterangan |
|---|---|---|
| `V+` | `VIN` (`5V`) | Suplai daya amplifier op-amp PH-4502C |
| `G` (Power GND) | `GND` | Ground daya |
| `G` (Analog GND) | `GND` | Ground referensi sinyal analog |
| `PO` (Analog Out) | `GPIO33` (`ADC1_CH5`) *(via pembagi `10kΩ` + `20kΩ`)* | Sinyal pH analog (0–5V diturunkan ke 0–3.33V) |
| `DO` / `TO` | *(tidak dipakai)* | Opsional |

> **Penting tentang Tegangan `PO` & Kalibrasi PH-4502C:**
> - **Pembagi Tegangan:** Pin ADC ESP32 maksimal **3.3V**. Pasang resistor **`10kΩ`** dari `PO` ke `GPIO33`, dan **`20kΩ`** dari `GPIO33` ke `GND`. Konfigurasi default firmware (`PH_VOLTAGE_DIVIDER_RATIO = 1.5f` di `include/config.h`) sudah menghitung rasio ini secara otomatis.
> - **Jika langsung tanpa resistor** (hanya untuk tes singkat di sekitar pH netral ~2.5V), ubah `PH_VOLTAGE_DIVIDER_RATIO` menjadi `1.0f` di `include/config.h`.
> - **Kalibrasi:** Celupkan probe ke larutan buffer **pH 7.00**, tunggu 30 detik hingga stabil, lalu klik **"Kalibrasi pH 7.0"** di Web Dashboard (atau kirim perintah `ph_cal 7`). Ulangi dengan buffer **pH 4.00** (`ph_cal 4`) untuk kalibrasi 2-titik. Data tersimpan permanen di memori NVS ESP32.

### E. Sensor Level Air Ultrasonik (`HC-SR04`) → ESP32

| Pin HC-SR04 | Pin ESP32 / Rangkaian | Keterangan |
|---|---|---|
| `VCC` | `VIN` (`5V`) | Suplai daya HC-SR04 |
| `TRIG` | `GPIO16` | Sinyal pemicu ultrasonik (3.3V dari ESP32 cukup) |
| `ECHO` | `GPIO17` *(via pembagi `1kΩ` + `2kΩ` atau `10kΩ` + `20kΩ`)* | **WAJIB** pembagi tegangan `5V → 3.33V`! |
| `GND` | `GND` | Ground bersama |

> **Penting tentang Keamanan & Kalibrasi `HC-SR04`:**
> - **Jangan pernah** menyambungkan pin `ECHO` (5V) langsung ke `GPIO17` ESP32. Pasang resistor seri **`1kΩ`** (atau `10kΩ`) dari `ECHO` ke `GPIO17`, lalu resistor **`2kΩ`** (atau `20kΩ`) dari `GPIO17` ke `GND`.
> - **Kalibrasi Tandon:** Nilai default `empty_cm = 40.0` (jarak saat tandon kosong) dan `full_cm = 5.0` (jarak saat penuh). Sesuaikan lewat tombol **"Set Tandon Penuh" / "Set Tandon Kosong"** di dashboard web atau perintah `tank_cfg <empty_cm> <full_cm>` (disimpan permanen di NVS).

### F. Buzzer 12mm 5V → ESP32 (`GPIO19`)

Lihat diagram lengkap di [skema-buzzer.svg](./skema-buzzer.svg).

| Opsi Rangkaian | Koneksi Pin | Keterangan |
|---|---|---|
| **Disarankan (Transistor NPN `2N2222`/`BC547`)** | `GPIO19` → `R 1kΩ` → **Basis (B)**; **Kolektor (C)** → Buzzer `(-)`; **Emitor (E)** → `GND`; Buzzer `(+)` → `VIN (5V)` | Suara maksimal 5V dan pin GPIO ESP32 aman dari arus lebih |
| **Modul PCB Buzzer 3-Pin** | `VCC` → `VIN (5V)` / `3V3`, `I/O` → `GPIO19`, `GND` → `GND` | Transistor driver biasanya sudah terpasang di PCB modul |
| **Langsung 2-Pin (Sementara)** | Buzzer `(+)` → `GPIO19` *(disarankan seri `R 100Ω`)*, Buzzer `(-)` → `GND` | Bisa langsung bunyi, namun suara lebih pelan karena suplai 3.3V |

> **Pola Nada Unik (Firmware `v0.8.0`):**
> - **Perangkat Hidup (Boot):** `C5 → E5 → G5 → C6` (4 nada naik)
> - **Relay CH1 (Pompa Nutrisi):** ON = `A5` (1 bip tegas) | OFF = `A5 → E5` (turun pendek-panjang)
> - **Relay CH2 (Pompa Sirkulasi):** ON = `B5 → D6` (2 bip naik) | OFF = `D6 → B5 → G5` (3 bip turun)
> - **Relay CH3 (Grow Light):** ON = `C6 → E6 → G6` (3 bip naik) | OFF = `G6 → E6 → C6` (3 bip turun cepat)
> - **Relay CH4 (Kipas / Exhaust):** ON = `G5 → C6 → G5` (bolak-balik) | OFF = `C6 → G5 → E5` (3 bip turun rendah)
> - **Semua Relay:** ON = `D5 → A5 → D6 → A6` (fanfare naik) | OFF = `A6 → D6 → A5 → D5` (4 nada turun)
> - Perintah serial: `buzzer test`, `buzzer boot`, `buzzer <1-4> [on|off]`, `buzzer all [on|off]`, `buzzer mute`, `buzzer unmute`.

---

## 3. Skema ASCII

```text
   +------------------------+          +-----------------------+          +---------------------------+
   |    DHT22 / AM2302      |          |    ESP32 DevKit V1    |          |   LCD 1602 + I2C Backpack |
   |    (Modul PCB 3-Pin)   |          |                       |          |   (PCF8574: 0x27 / 0x3F)  |
   |                        |          |                       |          |                           |
   |              VCC (+) o-+----------+--o 3V3                |          |                           |
   |                        |          |                 GPIO22 o---------+--o SCL                    |
   |             DATA (OUT) o--+       |                 GPIO21 o---------+--o SDA                    |
   |                        |  |       |                    GND o---------+--o GND                    |
   |              GND (-) o-+--+-------+--o GND                |          |                           |
   +------------------------+  |       |               VIN (5V) o---------+--o VCC (5V)               |
                               |       |                       |          +---------------------------+
                               |       |                  GPIO4 o--+
                               |       +-----------------------+   |
                               +-----------------------------------+
                                   (Jika DHT22 4-pin polos, pasang
                                    resistor 10kΩ antara VCC & DATA)
```

---

## 4. Catatan Penting Perangkat Keras

1. **Tegangan LCD 1602 & Logic Level Shifter:**
   - Panel LCD 1602 standar membutuhkan **`5V`** di pin `VCC` backpack agar teks terbaca jelas.
   - Backpack I2C umumnya memiliki resistor pull-up `SDA`/`SCL` ke `5V`, sedangkan GPIO ESP32 bekerja pada level logika **`3.3V`**. Banyak pengguna memasangnya langsung untuk uji coba singkat, tetapi untuk pemakaian kontinu jangka panjang sangat disarankan menambahkan **Logic Level Converter bidirectional 3.3V ↔ 5V** pada jalur `SDA` dan `SCL`.
   - Alternatif: lepaskan resistor pull-up internal pada PCB backpack I2C jika ingin menarik `SDA`/`SCL` ke `3.3V`, namun tetap beri daya `5V` ke LCD.

2. **Kontras LCD 1602:**
   - Jika lampu backlight menyala tetapi hanya tampak kotak hitam atau kosong, putar perlahan **trimpot (potensiometer biru kecil)** di belakang backpack I2C menggunakan obeng kecil.

3. **Auto-Deteksi Alamat I2C:**
   - Firmware secara otomatis memeriksa `0x27`, lalu `0x3F`, lalu seluruh rentang PCF8574 (`0x20–0x27`, `0x38–0x3F`).
   - Anda juga dapat menjalankan perintah **`i2c_scan`** dari dashboard web untuk memeriksa alamat perangkat I2C yang terdeteksi.

4. **Sumber Daya DHT22:**
   - Disarankan memberi daya DHT22 dari **`3V3`** ESP32 agar level logika `DATA` langsung cocok dengan `GPIO4` (3.3V) tanpa risiko tegangan berlebih.

---

## 5. Rencana Reservasi Pin ESP32 (Modul Berikutnya)

Saat menambah modul sensor hidroponik satu per satu, gunakan tabel pin berikut agar tidak bentrok dengan WiFi maupun modul sebelumnya:

| Pin ESP32 | Status | Peruntukan |
|---|---|---|
| `GPIO4` | **Dipakai** | DHT22 / AM2302 (`DATA`) |
| `GPIO21` | **Dipakai** | Bus I2C `SDA` (LCD 1602 & sensor I2C lain di masa depan) |
| `GPIO22` | **Dipakai** | Bus I2C `SCL` (LCD 1602 & sensor I2C lain di masa depan) |
| `GPIO25` | **Dipakai** | Relay CH1 — Pompa Nutrisi (`IN1`) |
| `GPIO26` | **Dipakai** | Relay CH2 — Pompa Sirkulasi (`IN2`) |
| `GPIO27` | **Dipakai** | Relay CH3 — Grow Light (`IN3`) |
| `GPIO18` | **Dipakai** | Relay CH4 — Kipas / Exhaust (`IN4`) |
| `GPIO19` | **Dipakai** | **Buzzer 12mm 5V** (sinyal PWM nada unik) |
| `GPIO33` (ADC1_CH5) | **Dipakai** | Sensor **pH Air (`PH-4502C` `PO`)** |
| `GPIO32` (ADC1_CH4) | **Dipakai** | Sensor **TDS / EC (`TDS Meter V1.0` `A`)** |
| `GPIO5` | **Dipakai** | Sensor **Suhu Air (`DS18B20` `DATA` + pull-up `4.7kΩ`)** |
| `GPIO34` (ADC1_CH6) | Cadangan | Analog *input-only* (mis. LDR cahaya / sensor level analog) |
| `GPIO35` (ADC1_CH7) | Cadangan | Analog *input-only* cadangan |
| `GPIO5` | Cadangan | **DS18B20** (suhu air nutrisi, 1-Wire) |
| `GPIO16` | **Dipakai** | Ultrasonik `HC-SR04` (`TRIG`) |
| `GPIO17` | **Dipakai** | Ultrasonik `HC-SR04` (`ECHO`, via pembagi tegangan `5V→3.3V`) |

> **Penting:** Ketika WiFi ESP32 aktif, **ADC2 tidak dapat digunakan** untuk pembacaan analog. Oleh karena itu sensor analog seperti pH dan TDS/EC wajib ditempatkan pada **ADC1 (`GPIO32`–`GPIO39`)**.
