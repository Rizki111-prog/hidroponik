#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "sensor_module.h"

/**
 * Registry dan orkestrator semua modul sensor yang terdaftar.
 * Memungkinkan penambahan modul satu per satu tanpa mengubah logika inti web server/LCD.
 */
class SensorManager {
public:
    static constexpr size_t MAX_MODULES = 16;

    SensorManager() = default;

    bool registerModule(SensorModule* module);
    void beginAll();
    void updateAll();
    bool forceReadAll();

    size_t getCount() const;
    SensorModule* getModule(size_t index) const;
    SensorModule* findById(const char* id) const;

    void appendToJson(JsonArray arr) const;

private:
    SensorModule* modules_[MAX_MODULES] = {nullptr};
    size_t count_ = 0;
};
