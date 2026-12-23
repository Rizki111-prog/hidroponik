#include "modules/ds18b20_module.h"

#include <cmath>

namespace {
float round1(float value) {
    return std::round(value * 10.0f) / 10.0f;
}
} // namespace

Ds18b20Module::Ds18b20Module(uint8_t pin, unsigned long readIntervalMs)
    : pin_(pin),
      readIntervalMs_(readIntervalMs),
      oneWire_(pin),
      sensors_(&oneWire_) {}

const char* Ds18b20Module::getId() const {
    return "ds18b20";
}

const char* Ds18b20Module::getName() const {
    return "Suhu Air (DS18B20)";
}

bool Ds18b20Module::begin() {
    sensors_.begin();
    sensors_.setResolution(11); // Resolusi 0.125°C, konversi ~375ms
    Serial.printf("[DS18B20] Init pada GPIO%u (ditemukan %d sensor)\n",
                  pin_, sensors_.getDeviceCount());
    return performRead();
}

void Ds18b20Module::update() {
    unsigned long now = millis();
    if (!hasAttempted_ || (now - lastAttemptMs_ >= readIntervalMs_)) {
        performRead();
    }
}

bool Ds18b20Module::forceRead() {
    return performRead();
}

bool Ds18b20Module::isHealthy() const {
    return hasValidReading_ && (consecutiveErrors_ == 0);
}

bool Ds18b20Module::performRead() {
    hasAttempted_ = true;
    lastAttemptMs_ = millis();
    ++totalReads_;

    sensors_.requestTemperatures();
    float tempC = sensors_.getTempCByIndex(0);

    if (tempC == DEVICE_DISCONNECTED_C || tempC < -55.0f || tempC > 125.0f) {
        ++consecutiveErrors_;
        Serial.printf("[DS18B20] Gagal membaca sensor pada GPIO%u (error beruntun: %u)\n",
                      pin_, static_cast<unsigned>(consecutiveErrors_));
        return false;
    }

    waterTempC_ = tempC;
    hasValidReading_ = true;
    consecutiveErrors_ = 0;
    lastSuccessMs_ = millis();
    return true;
}

float Ds18b20Module::getWaterTempC() const {
    return waterTempC_;
}

bool Ds18b20Module::hasValidReading() const {
    return hasValidReading_;
}

void Ds18b20Module::toJson(JsonObject obj) const {
    obj["id"] = getId();
    obj["name"] = getName();
    obj["type"] = "water_temperature";
    obj["pin"] = pin_;
    obj["healthy"] = isHealthy();
    obj["status"] = isHealthy() ? "ok" : (totalReads_ == 0 ? "waiting" : "error");
    obj["errors"] = consecutiveErrors_;
    obj["total_reads"] = totalReads_;

    if (hasValidReading_) {
        obj["last_update_sec_ago"] = (millis() - lastSuccessMs_) / 1000UL;
    } else {
        obj["last_update_sec_ago"] = nullptr;
    }

    JsonObject readings = obj["readings"].to<JsonObject>();
    if (hasValidReading_ && !std::isnan(waterTempC_)) {
        readings["water_temp_c"] = round1(waterTempC_);
    } else {
        readings["water_temp_c"] = nullptr;
    }
}

void Ds18b20Module::formatLcdLines(String& line1, String& line2) const {
    if (hasValidReading_ && consecutiveErrors_ == 0) {
        char buf1[17];
        snprintf(buf1, sizeof(buf1), "Suhu Air:%.1f%cC", waterTempC_, static_cast<char>(0xDF));
        line1 = buf1;
        line2 = (waterTempC_ >= 18.0f && waterTempC_ <= 26.0f)
                    ? "Status: IDEAL"
                    : (waterTempC_ < 18.0f ? "Status: DINGIN" : "Status: HANGAT");
    } else if (totalReads_ == 0) {
        line1 = "Sensor DS18B20";
        line2 = "Menunggu data...";
    } else {
        line1 = "Sensor DS18B20";
        line2 = "Error! Cek kabel";
    }
}
