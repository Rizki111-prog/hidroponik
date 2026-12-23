#include "modules/tds_module.h"

#include <Preferences.h>
#include <algorithm>
#include <cmath>

namespace {
constexpr size_t SAMPLE_COUNT = 15;
constexpr size_t TRIM_COUNT = 3; // Buang 3 terendah & 3 tertinggi
constexpr const char* NVS_NAMESPACE = "tds_cal";

float round1(float value) {
    return std::round(value * 10.0f) / 10.0f;
}

float round2(float value) {
    return std::round(value * 100.0f) / 100.0f;
}

float round3(float value) {
    return std::round(value * 1000.0f) / 1000.0f;
}
} // namespace

TdsModule::TdsModule(uint8_t pin,
                     unsigned long readIntervalMs,
                     float defaultKFactor,
                     float defaultTempC)
    : pin_(pin),
      readIntervalMs_(readIntervalMs),
      defaultKFactor_(defaultKFactor),
      tempC_(defaultTempC),
      kFactor_(defaultKFactor) {}

const char* TdsModule::getId() const {
    return "tds";
}

const char* TdsModule::getName() const {
    return "Sensor TDS Nutrisi (TDS v1.0)";
}

void TdsModule::loadCalibration() {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, true)) {
        kFactor_ = prefs.getFloat("k_factor", defaultKFactor_);
        prefs.end();
    }
    if (std::isnan(kFactor_) || kFactor_ < 0.2f || kFactor_ > 5.0f) {
        kFactor_ = defaultKFactor_;
    }
}

void TdsModule::saveCalibration() const {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false)) {
        prefs.putFloat("k_factor", kFactor_);
        prefs.end();
    }
}

bool TdsModule::begin() {
    analogReadResolution(12);
    analogSetPinAttenuation(pin_, ADC_11db);
    loadCalibration();

    Serial.printf("[TDS] Init pada GPIO%u (k_factor=%.3f, temp=%.1fC)\n",
                  pin_, kFactor_, tempC_);
    return performRead();
}

void TdsModule::update() {
    unsigned long now = millis();
    if (!hasAttempted_ || (now - lastAttemptMs_ >= readIntervalMs_)) {
        performRead();
    }
}

bool TdsModule::forceRead() {
    return performRead();
}

bool TdsModule::isHealthy() const {
    return hasValidReading_ && !std::isnan(tdsPpm_) && tdsPpm_ >= 0.0f;
}

float TdsModule::sampleAdcMillivolts() const {
    uint32_t samples[SAMPLE_COUNT];
    for (size_t i = 0; i < SAMPLE_COUNT; ++i) {
        samples[i] = analogReadMilliVolts(pin_);
        delayMicroseconds(500);
    }
    std::sort(samples, samples + SAMPLE_COUNT);

    uint32_t sum = 0;
    size_t count = 0;
    for (size_t i = TRIM_COUNT; i < SAMPLE_COUNT - TRIM_COUNT; ++i) {
        sum += samples[i];
        ++count;
    }
    return count > 0 ? (static_cast<float>(sum) / static_cast<float>(count)) : 0.0f;
}

float TdsModule::computeRawTdsPpm(float voltage) const {
    if (voltage <= 0.01f) {
        return 0.0f;
    }
    float compCoeff = 1.0f + 0.02f * (tempC_ - 25.0f);
    float vComp = voltage / compCoeff;
    float tds = (133.42f * vComp * vComp * vComp
               - 255.86f * vComp * vComp
               + 857.39f * vComp) * 0.5f;
    return (tds < 0.0f) ? 0.0f : tds;
}

bool TdsModule::performRead() {
    hasAttempted_ = true;
    lastAttemptMs_ = millis();
    ++totalReads_;

    float mv = sampleAdcMillivolts();
    voltage_ = mv / 1000.0f;

    float rawTds = computeRawTdsPpm(voltage_);
    tdsPpm_ = rawTds * kFactor_;
    if (tdsPpm_ < 0.0f) {
        tdsPpm_ = 0.0f;
    }
    ecMs_ = tdsPpm_ / 500.0f;

    hasValidReading_ = true;
    lastSuccessMs_ = millis();
    return true;
}

bool TdsModule::calibratePpm(float referencePpm) {
    if (referencePpm < 50.0f || referencePpm > 5000.0f) {
        return false;
    }
    performRead();

    float rawTds = computeRawTdsPpm(voltage_);
    if (rawTds < 10.0f) {
        Serial.printf("[TDS] Kalibrasi ditolak: tegangan terlalu rendah (%.3fV, raw=%.1f ppm).\n",
                      voltage_, rawTds);
        return false;
    }

    float newK = referencePpm / rawTds;
    if (newK < 0.2f || newK > 5.0f) {
        Serial.printf("[TDS] Kalibrasi ditolak: k_factor tidak wajar (%.3f).\n", newK);
        return false;
    }

    kFactor_ = newK;
    saveCalibration();
    performRead();
    Serial.printf("[TDS] Kalibrasi %.0f ppm -> k_factor = %.3f\n", referencePpm, kFactor_);
    return true;
}

void TdsModule::resetCalibration() {
    kFactor_ = defaultKFactor_;
    saveCalibration();
    performRead();
    Serial.println("[TDS] Kalibrasi direset ke default (k_factor = 1.000).");
}

float TdsModule::getTdsPpm() const {
    return tdsPpm_;
}

float TdsModule::getEcMs() const {
    return ecMs_;
}

float TdsModule::getVoltage() const {
    return voltage_;
}

float TdsModule::getKFactor() const {
    return kFactor_;
}

const char* TdsModule::getCategory() const {
    if (!hasValidReading_ || std::isnan(tdsPpm_)) {
        return "menunggu";
    }
    if (tdsPpm_ < 50.0f) {
        return "air murni";
    }
    if (tdsPpm_ < 400.0f) {
        return "rendah";
    }
    if (tdsPpm_ <= 1200.0f) {
        return "ideal hidroponik";
    }
    return "pekat / tinggi";
}

void TdsModule::toJson(JsonObject obj) const {
    obj["id"] = getId();
    obj["name"] = getName();
    obj["type"] = "water_tds";
    obj["pin"] = pin_;
    obj["healthy"] = isHealthy();
    obj["status"] = isHealthy() ? "ok" : "waiting";
    obj["errors"] = 0;
    obj["total_reads"] = totalReads_;
    obj["category"] = getCategory();
    obj["last_update_sec_ago"] = hasValidReading_ ? ((millis() - lastSuccessMs_) / 1000UL) : 0UL;

    JsonObject readings = obj["readings"].to<JsonObject>();
    if (hasValidReading_ && !std::isnan(tdsPpm_)) {
        readings["tds_ppm"] = round1(tdsPpm_);
        readings["ec_ms"] = round2(ecMs_);
        readings["voltage"] = round3(voltage_);
    } else {
        readings["tds_ppm"] = nullptr;
        readings["ec_ms"] = nullptr;
        readings["voltage"] = nullptr;
    }

    JsonObject cal = obj["calibration"].to<JsonObject>();
    cal["k_factor"] = round3(kFactor_);
    cal["temp_c"] = tempC_;
}

void TdsModule::formatLcdLines(String& line1, String& line2) const {
    if (hasValidReading_ && !std::isnan(tdsPpm_)) {
        char buf1[17];
        char buf2[17];
        snprintf(buf1, sizeof(buf1), "TDS: %.0f ppm", tdsPpm_);
        snprintf(buf2, sizeof(buf2), "EC: %.2f mS/cm", ecMs_);
        line1 = buf1;
        line2 = buf2;
    } else {
        line1 = "Sensor TDS v1.0";
        line2 = "Menunggu data...";
    }
}
