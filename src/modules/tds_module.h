#pragma once

#include <Arduino.h>
#include "sensor_module.h"

/**
 * Modul 5: Sensor TDS / EC Air Nutrisi (TDS Meter V1.0).
 * - Output analog 0 - 2.3V aman langsung masuk ke ADC1 ESP32 (GPIO32).
 * - Menggunakan analogReadMilliVolts() dengan filter trimmed-mean 21 sampel.
 * - Mendukung kompensasi suhu air real-time dari sensor DS18B20.
 * - Mendukung kalibrasi 1-titik (faktor K) rata-rata 5 burst (105 sampel)
 *   yang disimpan permanen dan diverifikasi baca-balik di NVS.
 */
class TdsModule : public SensorModule {
public:
    TdsModule(uint8_t pin,
              unsigned long readIntervalMs,
              float defaultKFactor = 1.0f,
              float defaultTempC = 25.0f);

    const char* getId() const override;
    const char* getName() const override;
    bool begin() override;
    void update() override;
    bool forceRead() override;
    bool isHealthy() const override;
    void toJson(JsonObject obj) const override;
    void formatLcdLines(String& line1, String& line2) const override;

    // Pasok suhu air aktual dari DS18B20 untuk kompensasi TDS (~2%/°C)
    void setWaterTemperature(float tempC);

    // Kalibrasi dengan larutan standar TDS (mis. 342 ppm, 707 ppm, 1000 ppm)
    bool calibratePpm(float referencePpm);
    void resetCalibration();

    float getTdsPpm() const;
    float getEcMs() const;
    float getVoltage() const;
    float getKFactor() const;
    const char* getCategory() const;

private:
    bool performRead();
    float sampleAdcMillivolts(size_t sampleCount = 21, size_t trimCount = 4) const;
    float computeRawTdsPpm(float voltage) const;
    void loadCalibration();
    bool saveCalibration() const;

    uint8_t pin_;
    unsigned long readIntervalMs_;
    float defaultKFactor_;
    float defaultTempC_;
    float tempC_;
    bool usingLiveTemp_ = false;

    float kFactor_;
    float voltage_ = 0.0f;
    float tdsPpm_ = NAN;
    float ecMs_ = NAN;

    bool hasAttempted_ = false;
    bool hasValidReading_ = false;
    unsigned long lastAttemptMs_ = 0;
    unsigned long lastSuccessMs_ = 0;
    uint32_t totalReads_ = 0;
};
