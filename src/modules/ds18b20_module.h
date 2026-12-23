#pragma once

#include <Arduino.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include "sensor_module.h"

/**
 * Modul 6: Sensor Suhu Air Waterproof (DS18B20, 1-Wire).
 * Membutuhkan resistor pull-up 4.7kΩ antara pin DATA dan 3V3.
 */
class Ds18b20Module : public SensorModule {
public:
    Ds18b20Module(uint8_t pin, unsigned long readIntervalMs);

    const char* getId() const override;
    const char* getName() const override;
    bool begin() override;
    void update() override;
    bool forceRead() override;
    bool isHealthy() const override;
    void toJson(JsonObject obj) const override;
    void formatLcdLines(String& line1, String& line2) const override;

    float getWaterTempC() const;
    bool hasValidReading() const;

private:
    bool performRead();

    uint8_t pin_;
    unsigned long readIntervalMs_;
    OneWire oneWire_;
    DallasTemperature sensors_;

    float waterTempC_ = NAN;
    bool hasAttempted_ = false;
    bool hasValidReading_ = false;
    unsigned long lastAttemptMs_ = 0;
    unsigned long lastSuccessMs_ = 0;
    uint32_t consecutiveErrors_ = 0;
    uint32_t totalReads_ = 0;
};
