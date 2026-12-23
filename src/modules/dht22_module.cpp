#include "modules/dht22_module.h"

#include <cmath>
#include "config.h"

namespace {
float round1(float value) {
    return std::round(value * 10.0f) / 10.0f;
}
} // namespace

Dht22Module::Dht22Module(uint8_t pin, unsigned long readIntervalMs)
    : dht_(pin, DHT22),
      pin_(pin),
      readIntervalMs_(readIntervalMs) {}

const char* Dht22Module::getId() const {
    return "dht22";
}

const char* Dht22Module::getName() const {
    return "Suhu & Kelembapan Udara (DHT22)";
}

bool Dht22Module::begin() {
    dht_.begin();
    Serial.printf("[DHT22] Inisialisasi pada GPIO%u (interval %lu ms)\n", pin_, readIntervalMs_);
    // Beri jeda singkat sebelum pembacaan pertama agar sensor stabil setelah boot
    delay(250);
    return performRead();
}

void Dht22Module::update() {
    unsigned long now = millis();
    if (!hasAttempted_ || (now - lastAttemptMs_ >= readIntervalMs_)) {
        performRead();
    }
}

bool Dht22Module::forceRead() {
    unsigned long now = millis();
    // DHT22 secara fisik membutuhkan minimal 2 detik antar pembacaan
    if (hasAttempted_ && (now - lastAttemptMs_ < DHT_MIN_READ_GAP_MS)) {
        return hasValidReading_;
    }
    return performRead();
}

bool Dht22Module::isHealthy() const {
    return hasValidReading_ && (consecutiveErrors_ == 0);
}

void Dht22Module::toJson(JsonObject obj) const {
    obj["id"] = getId();
    obj["name"] = getName();
    obj["type"] = "air_temp_humidity";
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
    if (hasValidReading_ && !std::isnan(temperatureC_) && !std::isnan(humidityPct_)) {
        readings["temperature_c"] = round1(temperatureC_);
        readings["humidity_pct"] = round1(humidityPct_);
        if (!std::isnan(heatIndexC_)) {
            readings["heat_index_c"] = round1(heatIndexC_);
        } else {
            readings["heat_index_c"] = nullptr;
        }
    } else {
        readings["temperature_c"] = nullptr;
        readings["humidity_pct"] = nullptr;
        readings["heat_index_c"] = nullptr;
    }
}

void Dht22Module::formatLcdLines(String& line1, String& line2) const {
    if (hasValidReading_ && consecutiveErrors_ == 0) {
        char buf1[17];
        char buf2[17];
        // 0xDF adalah karakter simbol derajat pada ROM standar HD44780 LCD 1602
        snprintf(buf1, sizeof(buf1), "Suhu: %.1f%cC", temperatureC_, static_cast<char>(0xDF));
        snprintf(buf2, sizeof(buf2), "Lemb: %.1f%%", humidityPct_);
        line1 = buf1;
        line2 = buf2;
    } else if (totalReads_ == 0) {
        line1 = "Sensor DHT22";
        line2 = "Menunggu data...";
    } else {
        line1 = "Sensor DHT22";
        line2 = "Error! Cek kabel";
    }
}

float Dht22Module::getTemperatureC() const {
    return temperatureC_;
}

float Dht22Module::getHumidityPct() const {
    return humidityPct_;
}

float Dht22Module::getHeatIndexC() const {
    return heatIndexC_;
}

bool Dht22Module::hasValidReading() const {
    return hasValidReading_;
}

bool Dht22Module::performRead() {
    hasAttempted_ = true;
    lastAttemptMs_ = millis();
    ++totalReads_;

    float humidity = dht_.readHumidity();
    float tempC = dht_.readTemperature();

    if (std::isnan(humidity) || std::isnan(tempC)) {
        ++consecutiveErrors_;
        Serial.printf("[DHT22] Gagal membaca sensor pada GPIO%u (error beruntun: %u)\n",
                      pin_, static_cast<unsigned>(consecutiveErrors_));
        return false;
    }

    humidityPct_ = humidity;
    temperatureC_ = tempC;
    heatIndexC_ = dht_.computeHeatIndex(tempC, humidity, false);
    hasValidReading_ = true;
    consecutiveErrors_ = 0;
    lastSuccessMs_ = millis();
    return true;
}
