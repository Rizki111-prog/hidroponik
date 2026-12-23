# Project IoT Hidroponik — ESP32 + Server Linux (USB Serial)

Sistem monitoring dan kontrol hidroponik **modular** dengan arsitektur **terpisah**:
- **ESP32 (`v0.5.0`)** bertindak murni sebagai *hardware controller* (baca sensor, kontrol relay, tampil LCD 1602) — **tanpa WiFi / Web Server di dalam ESP32**.
- **Server Linux (`server/`)** menjalankan Web Server **FastAPI + Uvicorn + PySerial** yang terhubung ke ESP32 melalui kabel **USB Serial (115200 bps, protokol NDJSON)**.

```text
+-----------------------+      USB Serial       +------------------------+       HTTP        +---------+
| Sensor & Aktuator     |  <-- 115200 bps -->   |  Server Linux          |  <------------->  | Browser |
| - DHT22 (GPIO4)       |     NDJSON (JSON/ln)  |  FastAPI + PySerial    |    Port 8000      | HP / PC |
| - PH-4502C (GPIO33)   |                       |  (server/app.py)       |                   |         |
| - HC-SR04 (16/17)     |                       +------------------------+                   +---------+
| - Relay 4CH (25/26/   |
|   27/18)              |
| - LCD 1602 I2C (21/22)|
+-----------------------+
```

### Keuntungan Arsitektur Ini
- **Stabil & hemat daya:** Tanpa WiFi di ESP32, arus puncak jauh lebih kecil sehingga mengurangi risiko *brownout* / boot-loop saat LCD 1602 & sensor aktif.
- **Firmware ringan:** RAM turun ke ~**6,9%** (22 KB) dan Flash ke ~**28,1%** (367 KB).
- **Mudah dikembangkan:** Logging database, otomasi jadwal, Telegram bot, atau dashboard lanjutan cukup dibuat di sisi server Linux tanpa perlu upload ulang ESP32.

---

## Skema Rangkaian Hardware

- Modul 1 (DHT22 + LCD 1602 I2C): [docs/skema-rangkaian.svg](./docs/skema-rangkaian.svg)
- Modul 2 (Relay 4-Channel `SRD-05VDC-SL-C`): [docs/skema-relay-4ch.svg](./docs/skema-relay-4ch.svg)
- Modul 3 (Sensor pH `PH-4502C`): [docs/skema-ph-4502c.svg](./docs/skema-ph-4502c.svg)
- Modul 4 (Sensor Level Air `HC-SR04`): [docs/skema-hc-sr04.svg](./docs/skema-hc-sr04.svg)
- Tabel pinout, catatan daya & reservasi pin: [docs/skema-rangkaian.md](./docs/skema-rangkaian.md)

Ringkasan koneksi cepat:
- **LCD 1602 I2C**: `GND → GND`, `VCC → VIN (5V)`, `SDA → GPIO21`, `SCL → GPIO22`
- **DHT22 / AM2302**: `VCC → 3V3`, `DATA → GPIO4`, `GND → GND` *(tambah resistor `10kΩ` antara `VCC`–`DATA` jika 4-pin polos)*
- **Relay 4-CH (`SRD-05VDC-SL-C`)**: `IN1 → GPIO25`, `IN2 → GPIO26`, `IN3 → GPIO27`, `IN4 → GPIO18`, `VCC → 3V3` *(lepas jumper `JD-VCC`, suplai `JD-VCC` + `GND` dari adaptor 5V 2A)*
- **PH-4502C**: `V+ → VIN (5V)`, `G → GND`, `PO → GPIO33` *(via pembagi tegangan `10kΩ` + `20kΩ`)*
- **HC-SR04**: `VCC → VIN (5V)`, `TRIG → GPIO16`, `ECHO → GPIO17` *(**WAJIB** pembagi tegangan `1kΩ` + `2kΩ` atau `10kΩ` + `20kΩ`)*, `GND → GND`

---

## Struktur Proyek

```text
project hidroponik/
├── platformio.ini                 # Konfigurasi PlatformIO (upload_speed = 115200)
├── include/
│   ├── config.h                   # Konfigurasi pin, interval, kalibrasi pH, serial baud
│   └── sensor_module.h            # Interface abstrak untuk semua modul sensor/aktuator
├── src/
│   ├── main.cpp                   # Entry point ESP32 (USB Serial mode)
│   ├── comm/
│   │   └── serial_bridge.h/.cpp   # Protokol NDJSON ESP32 <-> Server Linux
│   ├── core/
│   │   └── sensor_manager.h/.cpp  # Registry & orkestrator modul
│   ├── modules/
│   │   ├── dht22_module.h/.cpp    # Modul 1: DHT22 / AM2302
│   │   ├── relay_module.h/.cpp    # Modul 2: Relay 4-Channel SRD-05VDC-SL-C
│   │   └── ph_module.h/.cpp       # Modul 3: Sensor pH PH-4502C + NVS calibration
│   └── display/
│       └── lcd_manager.h/.cpp     # Pengelola LCD 1602 I2C
├── server/
│   ├── app.py                     # FastAPI Web Server & REST API
│   ├── serial_bridge.py           # Client USB Serial (auto-detect, reconnect, heartbeat)
│   ├── static/index.html          # Dashboard Web (self-contained, offline-ready)
│   ├── requirements.txt           # Dependency Python
│   ├── start.sh                   # Script jalankan server Linux
│   └── hidroponik-web.service     # Template systemd untuk auto-start di Linux
└── docs/
    ├── skema-rangkaian.svg
    ├── skema-relay-4ch.svg
    ├── skema-ph-4502c.svg
    └── skema-rangkaian.md
```

---

## 1. Build & Upload Firmware ESP32

```bash
pio run
pio run -t upload --upload-port /dev/ttyUSB0
```

> Jika server Linux sedang berjalan dan memegang `/dev/ttyUSB0`, **hentikan dulu server** sebelum melakukan upload firmware.

---

## 2. Menjalankan Web Server Eksternal di Linux

### Persiapan Izin USB Serial (sekali saja)
Pastikan user Linux memiliki izin membaca `/dev/ttyUSB0`:
```bash
sudo usermod -aG dialout "$USER"
# logout lalu login kembali agar perubahan grup aktif
```

### Jalankan Server
```bash
./server/start.sh
```
Secara default server berjalan di **`http://0.0.0.0:8000`** (buka `http://localhost:8000` atau `http://<IP-SERVER-LINUX>:8000` dari browser).

Untuk menentukan port USB secara manual:
```bash
SERIAL_PORT=/dev/ttyUSB0 PORT=8000 ./server/start.sh
```

### Auto-start dengan `systemd` (Opsional)
```bash
sudo cp server/hidroponik-web.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now hidroponik-web.service
sudo systemctl status hidroponik-web.service
```

---

## 3. Protokol USB Serial (NDJSON, 115200 bps)

**ESP32 → Server Linux:**
- `{"event":"boot","device":"Hidroponik-ESP32","firmware":"0.4.0","baud":115200,...}`
- `{"event":"telemetry","device":"Hidroponik-ESP32","uptime_sec":12,"lcd":{...},"modules":[...]}` (otomatis tiap 2 detik)
- `{"event":"response","id":"req-1","ok":true,"cmd":"relay",...}`

**Server Linux → ESP32:**
- Format JSON: `{"id":"req-1","cmd":"relay","arg":"1 on"}\n`
- Format teks manual (via serial monitor): `relay 1 on`, `status`, `help`

---

## 4. REST API Server Linux

| Method | Endpoint | Fungsi |
|---|---|---|
| `GET` | `/` | Dashboard monitoring & kontrol hidroponik |
| `GET` | `/api/health` | Status server Linux & koneksi USB Serial |
| `GET` | `/api/status` | Status gabungan server Linux + telemetri terbaru ESP32 |
| `GET` | `/api/ports` | Daftar port USB serial yang terdeteksi |
| `POST` | `/api/reconnect` | Sambung ulang port USB (`{"port":"auto"}` atau `{"port":"/dev/ttyUSB0"}`) |
| `GET` | `/api/logs?limit=50` | Log event USB Serial terbaru |
| `POST` / `GET` | `/api/command` | Kirim perintah ke ESP32 (`{"cmd":"...","arg":"..."}`) |

### Daftar Perintah ke ESP32 (`cmd`)

| `cmd` | `arg` | Fungsi |
|---|---|---|
| `ping` | — | Cek koneksi USB Serial (`pong`) |
| `help` | — | Tampilkan daftar perintah |
| `status` | — | Ambil status lengkap perangkat & modul |
| `refresh` | — | Paksa baca ulang semua modul sensor |
| `relay` | `1-4\|all` `on\|off\|toggle` | Kontrol Relay 4-Channel |
| `ph_cal` | `7` / `4` / `10` / `reset` | Kalibrasi sensor pH PH-4502C (disimpan di NVS) |
| `tank_cfg` | `<empty> <full>` / `empty` / `full` / `reset` | Kalibrasi tinggi tandon HC-SR04 (disimpan di NVS) |
| `lcd_backlight` | `on` / `off` / `toggle` | Nyalakan/matikan backlight LCD |
| `lcd_msg` | `Baris1\|Baris2` | Tampilkan pesan sementara di LCD |
| `lcd_page` | `next` / `0`, `1`, ... | Pindah halaman tampilan LCD |
| `i2c_scan` | — | Pindai alamat perangkat di bus I2C |
| `reboot` | — | Restart ESP32 |

Contoh dengan `curl`:
```bash
curl http://localhost:8000/api/status
curl -X POST http://localhost:8000/api/command \
  -H "Content-Type: application/json" \
  -d '{"cmd":"relay","arg":"1 on"}'
curl -X POST http://localhost:8000/api/command \
  -H "Content-Type: application/json" \
  -d '{"cmd":"lcd_msg","arg":"Hidroponik|Server OK"}'
```
