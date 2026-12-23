#include "core/sensor_manager.h"

#include <cstring>

bool SensorManager::registerModule(SensorModule* module) {
    if (module == nullptr) {
        return false;
    }
    if (count_ >= MAX_MODULES) {
        Serial.printf("[SensorManager] Gagal mendaftarkan '%s': batas maksimum (%u) tercapai.\n",
                      module->getId(), static_cast<unsigned>(MAX_MODULES));
        return false;
    }
    modules_[count_++] = module;
    return true;
}

void SensorManager::beginAll() {
    for (size_t i = 0; i < count_; ++i) {
        SensorModule* mod = modules_[i];
        bool ok = mod->begin();
        Serial.printf("[SensorManager] Init modul '%s' (%s): %s\n",
                      mod->getId(), mod->getName(), ok ? "OK" : "BELUM SIAP / ERROR");
    }
}

void SensorManager::updateAll() {
    for (size_t i = 0; i < count_; ++i) {
        modules_[i]->update();
    }
}

bool SensorManager::forceReadAll() {
    bool allOk = true;
    for (size_t i = 0; i < count_; ++i) {
        if (!modules_[i]->forceRead()) {
            allOk = false;
        }
    }
    return allOk;
}

size_t SensorManager::getCount() const {
    return count_;
}

SensorModule* SensorManager::getModule(size_t index) const {
    if (index >= count_) {
        return nullptr;
    }
    return modules_[index];
}

SensorModule* SensorManager::findById(const char* id) const {
    if (id == nullptr) {
        return nullptr;
    }
    for (size_t i = 0; i < count_; ++i) {
        if (std::strcmp(modules_[i]->getId(), id) == 0) {
            return modules_[i];
        }
    }
    return nullptr;
}

void SensorManager::appendToJson(JsonArray arr) const {
    for (size_t i = 0; i < count_; ++i) {
        JsonObject obj = arr.add<JsonObject>();
        modules_[i]->toJson(obj);
    }
}
