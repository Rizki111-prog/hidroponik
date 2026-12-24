#pragma once

#include <Arduino.h>

// =============================================================================
// Identitas Perangkat
// =============================================================================
constexpr const char* DEVICE_NAME = "Hidroponik-ESP32";
constexpr const char* FIRMWARE_VERSION = "0.9.1";

// =============================================================================
// Konfigurasi Komunikasi Dual: USB Serial & WiFi TCP (ESP32 <-> Server Linux)
// =============================================================================
constexpr uint32_t SERIAL_BAUD = 115200;
constexpr unsigned long TELEMETRY_INTERVAL_MS = 2000;   // Kirim telemetri NDJSON tiap 2 detik
constexpr unsigned long SERVER_LINK_TIMEOUT_MS = 12000; // Status "Server: Online" jika ada perintah/ping

constexpr uint16_t WIFI_TCP_PORT = 8888;
constexpr uint16_t OTA_PORT = 3232;
constexpr const char* WIFI_MDNS_HOST = "hidroponik";
constexpr unsigned long WIFI_RECONNECT_INTERVAL_MS = 10000;
constexpr const char* WIFI_NVS_NAMESPACE = "wifi_cfg";

// =============================================================================
// Konfigurasi Pin Aktif
// =============================================================================
// Modul 1: Sensor Suhu & Kelembapan Udara (DHT22 / AM2302) + LCD 1602 I2C
constexpr uint8_t PIN_DHT22 = 4;     // GPIO4 (Data DHT22 / AM2302)
constexpr uint8_t PIN_I2C_SDA = 21;  // GPIO21 (SDA LCD 1602 I2C backpack)
constexpr uint8_t PIN_I2C_SCL = 22;  // GPIO22 (SCL LCD 1602 I2C backpack)

// Modul 2: Relay 4-Channel SRD-05VDC-SL-C
// Sebagian besar modul relay biru SRD-05VDC-SL-C bersifat Active-LOW (LOW = ON, HIGH = OFF).
// Ubah ke false jika modul relay Anda bertipe Active-HIGH.
constexpr bool RELAY_ACTIVE_LOW = true;
constexpr uint8_t PIN_RELAY_1 = 25;  // CH1: Pompa Nutrisi
constexpr uint8_t PIN_RELAY_2 = 26;  // CH2: Pompa Sirkulasi
constexpr uint8_t PIN_RELAY_3 = 27;  // CH3: Grow Light
constexpr uint8_t PIN_RELAY_4 = 18;  // CH4: Kipas / Exhaust

constexpr const char* RELAY_NAME_1 = "Pompa Nutrisi";
constexpr const char* RELAY_NAME_2 = "Pompa Sirkulasi";
constexpr const char* RELAY_NAME_3 = "Grow Light";
constexpr const char* RELAY_NAME_4 = "Kipas / Exhaust";

// Modul 3: Sensor pH Air (PH-4502C)
// Koneksi langsung PO -> GPIO33 tanpa pembagi tegangan (PH_VOLTAGE_DIVIDER_RATIO = 1.0f).
// Catatan: pastikan PO tidak melebihi 3.3V (aman pada rentang hidroponik pH ~5-8).
constexpr uint8_t PIN_PH_SENSOR = 33;
constexpr unsigned long PH_READ_INTERVAL_MS = 2000;
constexpr float PH_VOLTAGE_DIVIDER_RATIO = 1.0f;
constexpr float PH_DEFAULT_V_AT_7 = 2.50f;
constexpr float PH_DEFAULT_VOLTS_PER_PH = 0.18f;

// Modul 4: Sensor Level Air Ultrasonik (HC-SR04)
// PENTING: Pin ECHO HC-SR04 mengeluarkan 5V, sedangkan GPIO ESP32 maksimal 3.3V!
// WAJIB gunakan pembagi tegangan pada jalur ECHO -> GPIO17 (mis. 1kΩ + 2kΩ atau 10kΩ + 20kΩ).
constexpr uint8_t PIN_ULTRASONIC_TRIG = 16;
constexpr uint8_t PIN_ULTRASONIC_ECHO = 17;
constexpr unsigned long ULTRASONIC_READ_INTERVAL_MS = 500;   // Cepat merespons deteksi objek
constexpr unsigned long ULTRASONIC_PULSE_TIMEOUT_US = 25000; // ~4.2 meter maksimum
constexpr float ULTRASONIC_PRESENCE_CM = 50.0f;              // Backlight ON jika objek <= 50 cm
constexpr unsigned long ULTRASONIC_PRESENCE_HOLD_MS = 2000;  // Tahan ON 2 detik agar tidak berkedip
constexpr float TANK_DEFAULT_EMPTY_CM = 40.0f; // Jarak sensor ke dasar/batas kosong tandon
constexpr float TANK_DEFAULT_FULL_CM = 5.0f;   // Jarak sensor ke permukaan air saat penuh

// Modul 5: Sensor TDS / EC Air Nutrisi (TDS Meter V1.0)
// Output analog TDS Meter V1.0 adalah 0 - 2.3V sehingga aman langsung ke GPIO32 (ADC1_CH4).
constexpr uint8_t PIN_TDS_SENSOR = 32;
constexpr unsigned long TDS_READ_INTERVAL_MS = 2000;
constexpr float TDS_DEFAULT_K_FACTOR = 1.0f;   // Faktor kalibrasi default
constexpr float TDS_DEFAULT_TEMP_C = 25.0f;    // Suhu air acuan untuk kompensasi TDS

// Modul 6: Sensor Suhu Air Waterproof (DS18B20, 1-Wire)
// Wajib pasang resistor pull-up 4.7kΩ antara kabel DATA (kuning/putih) dan VCC (3.3V).
constexpr uint8_t PIN_DS18B20 = 5;
constexpr unsigned long DS18B20_READ_INTERVAL_MS = 2000;

// Modul 7: Buzzer 12mm 5V (Notifikasi nada berbeda saat boot & tiap relay aktif)
// Disarankan melalui driver transistor NPN (2N2222/BC547 + 1kΩ) atau modul buzzer 3-pin.
constexpr uint8_t PIN_BUZZER = 19;

// =============================================================================
// Rencana Reservasi Pin untuk Modul Hidroponik Berikutnya (Referensi)
// =============================================================================
//   GPIO34 (ADC1_CH6) -> Cadangan analog (input-only) / sensor cahaya LDR
//   GPIO35 (ADC1_CH7) -> Cadangan analog (input-only) / level air analog

// =============================================================================
// Konfigurasi LCD 1602 I2C
// =============================================================================
constexpr uint8_t LCD_COLS = 16;
constexpr uint8_t LCD_ROWS = 2;
constexpr uint8_t LCD_I2C_ADDR_PRIMARY = 0x27;
constexpr uint8_t LCD_I2C_ADDR_FALLBACK = 0x3F;
constexpr unsigned long LCD_ROTATE_INTERVAL_MS = 4000;
constexpr unsigned long LCD_MSG_DURATION_MS = 5000;

// =============================================================================
// Konfigurasi Sensor DHT22 / AM2302
// =============================================================================
constexpr unsigned long DHT_READ_INTERVAL_MS = 2500;
constexpr unsigned long DHT_MIN_READ_GAP_MS = 2000; // Batas fisik minimum DHT22
