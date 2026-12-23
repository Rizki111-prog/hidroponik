#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

/**
 * Antarmuka standar untuk setiap modul sensor pada sistem IoT hidroponik.
 * Untuk menambah sensor baru (mis. DS18B20, pH, TDS/EC, level air),
 * cukup buat kelas turunan SensorModule lalu daftarkan ke SensorManager.
 */
class SensorModule {
public:
    virtual ~SensorModule() = default;

    // ID singkat unik untuk API/JSON (mis. "dht22", "ph", "tds")
    virtual const char* getId() const = 0;

    // Nama yang ditampilkan di Web UI dan log
    virtual const char* getName() const = 0;

    // Inisialisasi hardware sensor
    virtual bool begin() = 0;

    // Dipanggil terus di loop() secara non-blocking
    virtual void update() = 0;

    // Meminta pembacaan ulang secepatnya (tetap menghormati batas fisik sensor)
    virtual bool forceRead() = 0;

    // Status kesehatan sensor saat ini
    virtual bool isHealthy() const = 0;

    // Serialisasi status dan pembacaan ke JSON (ArduinoJson v7)
    virtual void toJson(JsonObject obj) const = 0;

    // Format 2 baris teks untuk LCD 1602 (maksimal 16 karakter per baris)
    virtual void formatLcdLines(String& line1, String& line2) const = 0;
};
