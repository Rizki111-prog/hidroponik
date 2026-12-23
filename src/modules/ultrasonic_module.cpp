#include "modules/ultrasonic_module.h"

#include <Preferences.h>
#include <algorithm>
#include <cmath>
#include "config.h"

namespace {
constexpr size_t PING_SAMPLES = 3;
constexpr unsigned long INTER_PING_DELAY_MS = 15;
constexpr const char* NVS_NAMESPACE = "tank_cfg";
constexpr float MIN_VALID_CM = 2.0f;
constexpr float MAX_VALID_CM = 400.0f;

float round1(float value) {
    return std::round(value * 10.0f) / 10.0f;
}
} // namespace

UltrasonicModule::UltrasonicModule(uint8_t trigPin,
                                   uint8_t echoPin,
                                   unsigned long readIntervalMs,
                                   float defaultEmptyCm,
                                   float defaultFullCm,
                                   float presenceThresholdCm)
    : trigPin_(trigPin),
      echoPin_(echoPin),
      readIntervalMs_(readIntervalMs),
      defaultEmptyCm_(defaultEmptyCm),
      defaultFullCm_(defaultFullCm),
      emptyCm_(defaultEmptyCm),
      fullCm_(defaultFullCm),
      presenceThresholdCm_(presenceThresholdCm) {}

const char* UltrasonicModule::getId() const {
    return "hcsr04";
}

const char* UltrasonicModule::getName() const {
    return "Sensor Level Air (HC-SR04)";
}

void UltrasonicModule::loadConfig() {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, true)) {
        emptyCm_ = prefs.getFloat("empty_cm", defaultEmptyCm_);
        fullCm_ = prefs.getFloat("full_cm", defaultFullCm_);
        prefs.end();
    }
    if (std::isnan(emptyCm_) || std::isnan(fullCm_) ||
        fullCm_ < MIN_VALID_CM || emptyCm_ > MAX_VALID_CM || emptyCm_ <= fullCm_ + 2.0f) {
        emptyCm_ = defaultEmptyCm_;
        fullCm_ = defaultFullCm_;
    }
}

void UltrasonicModule::saveConfig() const {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false)) {
        prefs.putFloat("empty_cm", emptyCm_);
        prefs.putFloat("full_cm", fullCm_);
        prefs.end();
    }
}

bool UltrasonicModule::begin() {
    pinMode(trigPin_, OUTPUT);
    digitalWrite(trigPin_, LOW);
    pinMode(echoPin_, INPUT);

    loadConfig();
    delay(50);
    return performRead();
}

void UltrasonicModule::update() {
    unsigned long now = millis();
    if (!hasAttempted_ || (now - lastAttemptMs_ >= readIntervalMs_)) {
        performRead();
    }
}

bool UltrasonicModule::forceRead() {
    return performRead();
}

bool UltrasonicModule::isHealthy() const {
    return hasValidReading_ && (consecutiveErrors_ == 0);
}

float UltrasonicModule::measureOnceCm() const {
    digitalWrite(trigPin_, LOW);
    delayMicroseconds(2);
    digitalWrite(trigPin_, HIGH);
    delayMicroseconds(10);
    digitalWrite(trigPin_, LOW);

    unsigned long durationUs = pulseIn(echoPin_, HIGH, ULTRASONIC_PULSE_TIMEOUT_US);
    if (durationUs == 0) {
        return NAN;
    }

    float cm = (static_cast<float>(durationUs) * 0.0343f) / 2.0f;
    if (cm < MIN_VALID_CM || cm > MAX_VALID_CM) {
        return NAN;
    }
    return cm;
}

void UltrasonicModule::recalculateLevel() {
    if (!hasValidReading_ || std::isnan(distanceCm_)) {
        waterLevelCm_ = NAN;
        fillPct_ = NAN;
        return;
    }

    float level = emptyCm_ - distanceCm_;
    waterLevelCm_ = (level < 0.0f) ? 0.0f : level;

    float span = emptyCm_ - fullCm_;
    if (span <= 0.1f) {
        fillPct_ = 0.0f;
    } else {
        float pct = ((emptyCm_ - distanceCm_) / span) * 100.0f;
        if (pct < 0.0f) {
            pct = 0.0f;
        } else if (pct > 100.0f) {
            pct = 100.0f;
        }
        fillPct_ = pct;
    }
}

bool UltrasonicModule::performRead() {
    hasAttempted_ = true;
    lastAttemptMs_ = millis();
    ++totalReads_;

    float valid[PING_SAMPLES];
    size_t validCount = 0;

    for (size_t i = 0; i < PING_SAMPLES; ++i) {
        float d = measureOnceCm();
        if (!std::isnan(d)) {
            valid[validCount++] = d;
        }
        if (i + 1 < PING_SAMPLES) {
            delay(INTER_PING_DELAY_MS);
        }
    }

    if (validCount == 0) {
        ++consecutiveErrors_;
        return false;
    }

    std::sort(valid, valid + validCount);
    distanceCm_ = valid[validCount / 2];
    hasValidReading_ = true;
    consecutiveErrors_ = 0;
    lastSuccessMs_ = millis();
    recalculateLevel();
    return true;
}

bool UltrasonicModule::setTankConfig(float emptyCm, float fullCm) {
    if (std::isnan(emptyCm) || std::isnan(fullCm)) {
        return false;
    }
    if (fullCm < MIN_VALID_CM || emptyCm > MAX_VALID_CM || emptyCm <= fullCm + 2.0f) {
        return false;
    }
    emptyCm_ = emptyCm;
    fullCm_ = fullCm;
    saveConfig();
    recalculateLevel();
    return true;
}

bool UltrasonicModule::calibrateEmptyFromCurrent() {
    if (!performRead() || std::isnan(distanceCm_)) {
        return false;
    }
    if (distanceCm_ <= fullCm_ + 2.0f || distanceCm_ > MAX_VALID_CM) {
        return false;
    }
    emptyCm_ = distanceCm_;
    saveConfig();
    recalculateLevel();
    return true;
}

bool UltrasonicModule::calibrateFullFromCurrent() {
    if (!performRead() || std::isnan(distanceCm_)) {
        return false;
    }
    if (distanceCm_ < MIN_VALID_CM || emptyCm_ <= distanceCm_ + 2.0f) {
        return false;
    }
    fullCm_ = distanceCm_;
    saveConfig();
    recalculateLevel();
    return true;
}

void UltrasonicModule::resetTankConfig() {
    emptyCm_ = defaultEmptyCm_;
    fullCm_ = defaultFullCm_;
    saveConfig();
    recalculateLevel();
}

float UltrasonicModule::getDistanceCm() const {
    return distanceCm_;
}

float UltrasonicModule::getWaterLevelCm() const {
    return waterLevelCm_;
}

float UltrasonicModule::getFillPct() const {
    return fillPct_;
}

float UltrasonicModule::getEmptyCm() const {
    return emptyCm_;
}

float UltrasonicModule::getFullCm() const {
    return fullCm_;
}

float UltrasonicModule::getPresenceThresholdCm() const {
    return presenceThresholdCm_;
}

bool UltrasonicModule::isObjectDetected() const {
    return hasValidReading_ &&
           (consecutiveErrors_ == 0) &&
           !std::isnan(distanceCm_) &&
           (distanceCm_ <= presenceThresholdCm_);
}

const char* UltrasonicModule::getCategory() const {
    if (totalReads_ == 0) {
        return "menunggu";
    }
    if (isObjectDetected()) {
        return "objek terdeteksi";
    }
    return "tidak ada objek";
}

void UltrasonicModule::toJson(JsonObject obj) const {
    bool detected = isObjectDetected();
    obj["id"] = getId();
    obj["name"] = getName();
    obj["type"] = "water_level";
    obj["pin"] = trigPin_;
    obj["echo_pin"] = echoPin_;
    obj["healthy"] = isHealthy();
    obj["status"] = isHealthy() ? "ok" : (totalReads_ == 0 ? "waiting" : "error");
    obj["errors"] = consecutiveErrors_;
    obj["total_reads"] = totalReads_;
    obj["category"] = getCategory();
    obj["object_detected"] = detected;
    obj["presence_threshold_cm"] = round1(presenceThresholdCm_);

    if (hasValidReading_) {
        obj["last_update_sec_ago"] = (millis() - lastSuccessMs_) / 1000UL;
    } else {
        obj["last_update_sec_ago"] = nullptr;
    }

    JsonObject readings = obj["readings"].to<JsonObject>();
    if (hasValidReading_ && consecutiveErrors_ == 0 && !std::isnan(distanceCm_)) {
        readings["distance_cm"] = round1(distanceCm_);
    } else {
        readings["distance_cm"] = nullptr;
    }
    readings["object_detected"] = detected ? "YA" : "TIDAK";

    JsonObject tankCfg = obj["tank_config"].to<JsonObject>();
    tankCfg["empty_cm"] = round1(emptyCm_);
    tankCfg["full_cm"] = round1(fullCm_);
}

void UltrasonicModule::formatLcdLines(String& line1, String& line2) const {
    if (isObjectDetected()) {
        char buf2[17];
        snprintf(buf2, sizeof(buf2), "Jarak: %.1f cm", distanceCm_);
        line1 = "Objek Terdeteksi";
        line2 = buf2;
    } else if (hasValidReading_ && consecutiveErrors_ == 0 && !std::isnan(distanceCm_)) {
        char buf2[17];
        snprintf(buf2, sizeof(buf2), "Jarak: %.1f cm", distanceCm_);
        line1 = "Objek: Tidak Ada";
        line2 = buf2;
    } else if (totalReads_ == 0) {
        line1 = "Sensor HC-SR04";
        line2 = "Menunggu data...";
    } else {
        char buf2[17];
        snprintf(buf2, sizeof(buf2), "Jarak: > %.0f cm", presenceThresholdCm_);
        line1 = "Objek: Tidak Ada";
        line2 = buf2;
    }
}
