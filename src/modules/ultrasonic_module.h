#pragma once

#include <Arduino.h>
#include "sensor_module.h"

/**
 * Modul 4: Sensor Level Air Ultrasonik (HC-SR04).
 * - Mengukur jarak sensor ke permukaan air dengan median dari 3 sampel ping.
 * - Menghitung tinggi air (cm) dan persentase isi tandon (%) berdasarkan
 *   parameter empty_cm (jarak saat tandon kosong) & full_cm (jarak saat penuh)
 *   yang disimpan permanen di NVS (Preferences).
 */
class UltrasonicModule : public SensorModule {
public:
    UltrasonicModule(uint8_t trigPin,
                     uint8_t echoPin,
                     unsigned long readIntervalMs,
                     float defaultEmptyCm,
                     float defaultFullCm,
                     float presenceThresholdCm = 50.0f);

    const char* getId() const override;
    const char* getName() const override;
    bool begin() override;
    void update() override;
    bool forceRead() override;
    bool isHealthy() const override;
    void toJson(JsonObject obj) const override;
    void formatLcdLines(String& line1, String& line2) const override;

    // Kalibrasi dimensi tandon (disimpan di NVS)
    bool setTankConfig(float emptyCm, float fullCm);
    bool calibrateEmptyFromCurrent();
    bool calibrateFullFromCurrent();
    void resetTankConfig();

    float getDistanceCm() const;
    float getWaterLevelCm() const;
    float getFillPct() const;
    float getEmptyCm() const;
    float getFullCm() const;
    float getPresenceThresholdCm() const;
    bool isObjectDetected() const;
    const char* getCategory() const;

private:
    float measureOnceCm() const;
    bool performRead();
    void recalculateLevel();
    void loadConfig();
    void saveConfig() const;

    uint8_t trigPin_;
    uint8_t echoPin_;
    unsigned long readIntervalMs_;
    float defaultEmptyCm_;
    float defaultFullCm_;

    float emptyCm_;
    float fullCm_;
    float presenceThresholdCm_;

    float distanceCm_ = NAN;
    float waterLevelCm_ = NAN;
    float fillPct_ = NAN;

    bool hasAttempted_ = false;
    bool hasValidReading_ = false;
    unsigned long lastAttemptMs_ = 0;
    unsigned long lastSuccessMs_ = 0;
    uint32_t consecutiveErrors_ = 0;
    uint32_t totalReads_ = 0;
};
