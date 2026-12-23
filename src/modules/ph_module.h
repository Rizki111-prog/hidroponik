#pragma once

#include <Arduino.h>
#include "sensor_module.h"

/**
 * Modul 3: Sensor pH Air (PH-4502C).
 * - Membaca tegangan analog melalui ADC1 ESP32 menggunakan analogReadMilliVolts()
 *   dengan filter median-trimmed-mean untuk mengurangi noise pompa/listrik.
 * - Mendukung kalibrasi 1-titik (pH 7.00) maupun 2-titik (pH 7.00 + pH 4.00/10.00)
 *   yang disimpan permanen di NVS (Preferences).
 */
class PhModule : public SensorModule {
public:
    PhModule(uint8_t pin,
             unsigned long readIntervalMs,
             float dividerRatio,
             float defaultVAt7,
             float defaultVoltsPerPh);

    const char* getId() const override;
    const char* getName() const override;
    bool begin() override;
    void update() override;
    bool forceRead() override;
    bool isHealthy() const override;
    void toJson(JsonObject obj) const override;
    void formatLcdLines(String& line1, String& line2) const override;

    // Kalibrasi pH menggunakan larutan buffer standar (mis. 7.0, 4.0, 10.0)
    bool calibratePoint(float referencePh);
    void resetCalibration();

    float getPh() const;
    float getVoltagePo() const;
    float getVoltageAdc() const;
    float getVAt7() const;
    float getVoltsPerPh() const;
    const char* getCategory() const;

private:
    bool performRead();
    float sampleAdcMillivolts() const;
    void loadCalibration();
    void saveCalibration() const;

    uint8_t pin_;
    unsigned long readIntervalMs_;
    float dividerRatio_;
    float defaultVAt7_;
    float defaultVoltsPerPh_;

    float vAt7_;
    float voltsPerPh_;

    float voltageAdc_ = 0.0f;
    float voltagePo_ = 0.0f;
    float phValue_ = NAN;

    bool hasAttempted_ = false;
    bool hasValidReading_ = false;
    unsigned long lastAttemptMs_ = 0;
    unsigned long lastSuccessMs_ = 0;
    uint32_t totalReads_ = 0;
};
