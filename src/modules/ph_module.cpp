#include "modules/ph_module.h"

#include <Preferences.h>
#include <algorithm>
#include <cmath>

namespace {
constexpr size_t SAMPLE_COUNT = 15;
constexpr size_t TRIM_COUNT = 3; // Buang 3 terendah & 3 tertinggi
constexpr const char* NVS_NAMESPACE = "ph_cal";

float round2(float value) {
    return std::round(value * 100.0f) / 100.0f;
}

float round3(float value) {
    return std::round(value * 1000.0f) / 1000.0f;
}
} // namespace

PhModule::PhModule(uint8_t pin,
                   unsigned long readIntervalMs,
                   float dividerRatio,
                   float defaultVAt7,
                   float defaultVoltsPerPh)
    : pin_(pin),
      readIntervalMs_(readIntervalMs),
      dividerRatio_(dividerRatio),
      defaultVAt7_(defaultVAt7),
      defaultVoltsPerPh_(defaultVoltsPerPh),
      vAt7_(defaultVAt7),
      voltsPerPh_(defaultVoltsPerPh) {}

const char* PhModule::getId() const {
    return "ph4502c";
}

const char* PhModule::getName() const {
    return "Sensor pH Air (PH-4502C)";
}

void PhModule::loadCalibration() {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, true)) {
        vAt7_ = prefs.getFloat("v7", defaultVAt7_);
        voltsPerPh_ = prefs.getFloat("vpp", defaultVoltsPerPh_);
        prefs.end();
    }
    if (voltsPerPh_ < 0.05f || voltsPerPh_ > 0.50f || std::isnan(voltsPerPh_)) {
        voltsPerPh_ = defaultVoltsPerPh_;
    }
    if (vAt7_ < 1.0f || vAt7_ > 4.0f || std::isnan(vAt7_)) {
        vAt7_ = defaultVAt7_;
    }
}

void PhModule::saveCalibration() const {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false)) {
        prefs.putFloat("v7", vAt7_);
        prefs.putFloat("vpp", voltsPerPh_);
        prefs.end();
    }
}

bool PhModule::begin() {
    analogReadResolution(12);
    analogSetPinAttenuation(pin_, ADC_11db);
    loadCalibration();

    Serial.printf("[PH-4502C] Init pada GPIO%u (rasio=%.2f, V@pH7=%.3fV, slope=%.3fV/pH)\n",
                  pin_, dividerRatio_, vAt7_, voltsPerPh_);
    return performRead();
}

void PhModule::update() {
    unsigned long now = millis();
    if (!hasAttempted_ || (now - lastAttemptMs_ >= readIntervalMs_)) {
        performRead();
    }
}

bool PhModule::forceRead() {
    return performRead();
}

bool PhModule::isHealthy() const {
    return hasValidReading_ && !std::isnan(phValue_) && phValue_ >= 0.0f && phValue_ <= 14.0f;
}

float PhModule::sampleAdcMillivolts() const {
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

bool PhModule::performRead() {
    hasAttempted_ = true;
    lastAttemptMs_ = millis();
    ++totalReads_;

    float mv = sampleAdcMillivolts();
    voltageAdc_ = mv / 1000.0f;
    voltagePo_ = voltageAdc_ * dividerRatio_;

    // Pada PH-4502C, tegangan Po turun saat pH naik (asam = tegangan lebih tinggi, basa = lebih rendah)
    float rawPh = 7.0f + ((vAt7_ - voltagePo_) / voltsPerPh_);
    if (rawPh < 0.0f) {
        rawPh = 0.0f;
    } else if (rawPh > 14.0f) {
        rawPh = 14.0f;
    }

    phValue_ = rawPh;
    hasValidReading_ = true;
    lastSuccessMs_ = millis();
    return true;
}

bool PhModule::calibratePoint(float referencePh) {
    if (referencePh < 1.0f || referencePh > 13.0f) {
        return false;
    }
    performRead();

    // Titik netral (sekitar pH 7): perbarui tegangan referensi pH 7.00
    if (std::fabs(referencePh - 7.0f) <= 0.5f) {
        vAt7_ = voltagePo_;
        saveCalibration();
        performRead();
        Serial.printf("[PH-4502C] Kalibrasi titik pH %.2f -> V@pH7 = %.3f V\n", referencePh, vAt7_);
        return true;
    }

    // Titik asam/basa (mis. pH 4.01 atau pH 9.18 / 10.01): perbarui kemiringan (voltsPerPh)
    float deltaPh = referencePh - 7.0f;
    float newVoltsPerPh = (vAt7_ - voltagePo_) / deltaPh;
    if (newVoltsPerPh < 0.05f || newVoltsPerPh > 0.45f) {
        Serial.printf("[PH-4502C] Kalibrasi ditolak: slope tidak wajar (%.3f V/pH). Cek probe/wiring.\n",
                      newVoltsPerPh);
        return false;
    }

    voltsPerPh_ = newVoltsPerPh;
    saveCalibration();
    performRead();
    Serial.printf("[PH-4502C] Kalibrasi titik pH %.2f -> slope = %.3f V/pH\n",
                  referencePh, voltsPerPh_);
    return true;
}

void PhModule::resetCalibration() {
    vAt7_ = defaultVAt7_;
    voltsPerPh_ = defaultVoltsPerPh_;
    saveCalibration();
    performRead();
    Serial.println("[PH-4502C] Kalibrasi direset ke nilai default.");
}

float PhModule::getPh() const {
    return phValue_;
}

float PhModule::getVoltagePo() const {
    return voltagePo_;
}

float PhModule::getVoltageAdc() const {
    return voltageAdc_;
}

float PhModule::getVAt7() const {
    return vAt7_;
}

float PhModule::getVoltsPerPh() const {
    return voltsPerPh_;
}

const char* PhModule::getCategory() const {
    if (!hasValidReading_ || std::isnan(phValue_)) {
        return "menunggu";
    }
    if (phValue_ < 5.5f) {
        return "terlalu asam";
    }
    if (phValue_ <= 6.5f) {
        return "ideal hidroponik";
    }
    if (phValue_ <= 7.5f) {
        return "netral / agak basa";
    }
    return "terlalu basa";
}

void PhModule::toJson(JsonObject obj) const {
    obj["id"] = getId();
    obj["name"] = getName();
    obj["type"] = "water_ph";
    obj["pin"] = pin_;
    obj["healthy"] = isHealthy();
    obj["status"] = isHealthy() ? "ok" : "waiting";
    obj["errors"] = 0;
    obj["total_reads"] = totalReads_;
    obj["category"] = getCategory();
    obj["last_update_sec_ago"] = hasValidReading_ ? ((millis() - lastSuccessMs_) / 1000UL) : 0UL;

    JsonObject readings = obj["readings"].to<JsonObject>();
    if (hasValidReading_ && !std::isnan(phValue_)) {
        readings["ph"] = round2(phValue_);
        readings["voltage_po"] = round3(voltagePo_);
        readings["voltage_adc"] = round3(voltageAdc_);
    } else {
        readings["ph"] = nullptr;
        readings["voltage_po"] = nullptr;
        readings["voltage_adc"] = nullptr;
    }

    JsonObject cal = obj["calibration"].to<JsonObject>();
    cal["v_at_ph7"] = round3(vAt7_);
    cal["volts_per_ph"] = round3(voltsPerPh_);
    cal["divider_ratio"] = dividerRatio_;
}

void PhModule::formatLcdLines(String& line1, String& line2) const {
    if (hasValidReading_ && !std::isnan(phValue_)) {
        char buf1[17];
        char buf2[17];
        snprintf(buf1, sizeof(buf1), "pH Air: %.2f", phValue_);
        snprintf(buf2, sizeof(buf2), "Po:%.2fV %s", voltagePo_,
                 (phValue_ >= 5.5f && phValue_ <= 6.5f) ? "IDEAL" :
                 (phValue_ < 5.5f ? "ASAM" : "BASA"));
        line1 = buf1;
        line2 = buf2;
    } else {
        line1 = "Sensor PH-4502C";
        line2 = "Menunggu data...";
    }
}
