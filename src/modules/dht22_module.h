#pragma once

#include <Arduino.h>
#include <DHT.h>
#include "sensor_module.h"

/**
 * Modul 1: Sensor suhu udara & kelembapan udara menggunakan DHT22 / AM2302.
 */
class Dht22Module : public SensorModule {
public:
    Dht22Module(uint8_t pin, unsigned long readIntervalMs);

    const char* getId() const override;
    const char* getName() const override;
    bool begin() override;
    void update() override;
    bool forceRead() override;
    bool isHealthy() const override;
    void toJson(JsonObject obj) const override;
    void formatLcdLines(String& line1, String& line2) const override;

    float getTemperatureC() const;
    float getHumidityPct() const;
    float getHeatIndexC() const;
    bool hasValidReading() const;

private:
    bool performRead();

    DHT dht_;
    uint8_t pin_;
    unsigned long readIntervalMs_;

    float temperatureC_ = NAN;
    float humidityPct_ = NAN;
    float heatIndexC_ = NAN;

    bool hasAttempted_ = false;
    bool hasValidReading_ = false;
    unsigned long lastAttemptMs_ = 0;
    unsigned long lastSuccessMs_ = 0;
    uint32_t consecutiveErrors_ = 0;
    uint32_t totalReads_ = 0;
};
