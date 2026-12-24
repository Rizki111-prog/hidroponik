#include "modules/tds_module.h"

#include <Preferences.h>
#include <algorithm>
#include <cmath>

namespace {
constexpr size_t MAX_SAMPLES = 25;
constexpr size_t CAL_BURSTS = 5;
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
      defaultTempC_(defaultTempC),
      tempC_(defaultTempC),
      kFactor_(defaultKFactor) {}

const char* TdsModule::getId() const {
    return "tds";
}

const char* TdsModule::getName() const {
    return "Sensor TDS Nutrisi (TDS v1.0)";
}

void TdsModule::setWaterTemperature(float tempC) {
    if (!std::isnan(tempC) && tempC >= 5.0f && tempC <= 55.0f) {
        tempC_ = tempC;
        usingLiveTemp_ = true;
    }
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

bool TdsModule::saveCalibration() const {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) {
        return false;
    }
    prefs.putFloat("k_factor", kFactor_);
    float verify = prefs.getFloat("k_factor", NAN);
    prefs.end();
    return !std::isnan(verify) && std::fabs(verify - kFactor_) < 0.002f;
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

float TdsModule::sampleAdcMillivolts(size_t sampleCount, size_t trimCount) const {
    if (sampleCount == 0) {
        return 0.0f;
    }
    if (sampleCount > MAX_SAMPLES) {
        sampleCount = MAX_SAMPLES;
    }
    if (trimCount * 2 >= sampleCount) {
        trimCount = 0;
    }

    uint32_t samples[MAX_SAMPLES];
    for (size_t i = 0; i < sampleCount; ++i) {
        samples[i] = analogReadMilliVolts(pin_);
        delayMicroseconds(600);
    }
    std::sort(samples, samples + sampleCount);

    uint32_t sum = 0;
    size_t count = 0;
    for (size_t i = trimCount; i < sampleCount - trimCount; ++i) {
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

    float mv = sampleAdcMillivolts(21, 4);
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

    // Ambil 5 burst (masing-masing 21 sampel trimmed-mean = 105 sampel total, ~450ms)
    // lalu buang nilai terendah & tertinggi untuk hasil kalibrasi jauh lebih stabil.
    float bursts[CAL_BURSTS];
    for (size_t b = 0; b < CAL_BURSTS; ++b) {
        bursts[b] = sampleAdcMillivolts(21, 4);
        if (b + 1 < CAL_BURSTS) {
            delay(80);
        }
    }
    std::sort(bursts, bursts + CAL_BURSTS);

    float mvAvg = (bursts[1] + bursts[2] + bursts[3]) / 3.0f;
    voltage_ = mvAvg / 1000.0f;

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

    float prevK = kFactor_;
    kFactor_ = newK;
    if (!saveCalibration()) {
        kFactor_ = prevK;
        Serial.println("[TDS] Kalibrasi gagal: verifikasi simpan NVS tidak cocok.");
        return false;
    }

    performRead();
    Serial.printf("[TDS] Kalibrasi %.0f ppm -> k_factor = %.3f (temp=%.1fC, src=%s)\n",
                  referencePpm, kFactor_, tempC_, usingLiveTemp_ ? "ds18b20" : "default");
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
    cal["temp_c"] = round1(tempC_);
    cal["temp_source"] = usingLiveTemp_ ? "ds18b20" : "default";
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
