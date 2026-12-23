#include "modules/relay_module.h"

RelayModule::RelayModule(const ChannelConfig (&channels)[CHANNEL_COUNT], bool activeLow)
    : activeLow_(activeLow) {
    for (size_t i = 0; i < CHANNEL_COUNT; ++i) {
        channels_[i] = channels[i];
        states_[i] = false;
    }
}

const char* RelayModule::getId() const {
    return "relay4ch";
}

const char* RelayModule::getName() const {
    return "Modul Relay 4-Channel (SRD-05VDC-SL-C)";
}

void RelayModule::applyHardwareState(size_t index) {
    if (index >= CHANNEL_COUNT) {
        return;
    }
    bool on = states_[index];
    uint8_t level = activeLow_ ? (on ? LOW : HIGH) : (on ? HIGH : LOW);
    digitalWrite(channels_[index].pin, level);
}

bool RelayModule::begin() {
    for (size_t i = 0; i < CHANNEL_COUNT; ++i) {
        states_[i] = false;
        // Tulis level OFF terlebih dahulu sebelum pinMode OUTPUT agar relay tidak bunyi "klik" saat boot
        applyHardwareState(i);
        pinMode(channels_[i].pin, OUTPUT);
        applyHardwareState(i);
        Serial.printf("[Relay] CH%u (%s) -> GPIO%u (%s, awal=OFF)\n",
                      static_cast<unsigned>(i + 1),
                      channels_[i].name,
                      channels_[i].pin,
                      activeLow_ ? "Active-LOW" : "Active-HIGH");
    }
    initialized_ = true;
    lastChangeMs_ = millis();
    return true;
}

void RelayModule::update() {
    // Tidak ada polling periodik yang dibutuhkan untuk relay digital
}

bool RelayModule::forceRead() {
    return initialized_;
}

bool RelayModule::isHealthy() const {
    return initialized_;
}

bool RelayModule::setChannel(size_t channelNumber, bool on) {
    if (!initialized_ || channelNumber < 1 || channelNumber > CHANNEL_COUNT) {
        return false;
    }
    size_t idx = channelNumber - 1;
    states_[idx] = on;
    applyHardwareState(idx);
    lastChangeMs_ = millis();
    Serial.printf("[Relay] CH%u (%s) -> %s\n",
                  static_cast<unsigned>(channelNumber),
                  channels_[idx].name,
                  on ? "ON" : "OFF");
    return true;
}

bool RelayModule::toggleChannel(size_t channelNumber) {
    if (!initialized_ || channelNumber < 1 || channelNumber > CHANNEL_COUNT) {
        return false;
    }
    return setChannel(channelNumber, !states_[channelNumber - 1]);
}

void RelayModule::setAll(bool on) {
    if (!initialized_) {
        return;
    }
    for (size_t i = 0; i < CHANNEL_COUNT; ++i) {
        states_[i] = on;
        applyHardwareState(i);
    }
    lastChangeMs_ = millis();
    Serial.printf("[Relay] Semua channel -> %s\n", on ? "ON" : "OFF");
}

bool RelayModule::getChannelState(size_t channelNumber) const {
    if (channelNumber < 1 || channelNumber > CHANNEL_COUNT) {
        return false;
    }
    return states_[channelNumber - 1];
}

const char* RelayModule::getChannelName(size_t channelNumber) const {
    if (channelNumber < 1 || channelNumber > CHANNEL_COUNT) {
        return "";
    }
    return channels_[channelNumber - 1].name;
}

uint8_t RelayModule::getChannelPin(size_t channelNumber) const {
    if (channelNumber < 1 || channelNumber > CHANNEL_COUNT) {
        return 0;
    }
    return channels_[channelNumber - 1].pin;
}

bool RelayModule::isActiveLow() const {
    return activeLow_;
}

void RelayModule::toJson(JsonObject obj) const {
    obj["id"] = getId();
    obj["name"] = getName();
    obj["type"] = "relay_actuator";
    obj["active_low"] = activeLow_;
    obj["healthy"] = isHealthy();
    obj["status"] = isHealthy() ? "ok" : "error";
    obj["last_update_sec_ago"] = initialized_ ? ((millis() - lastChangeMs_) / 1000UL) : 0UL;

    JsonObject readings = obj["readings"].to<JsonObject>();
    readings["ch1"] = states_[0] ? "ON" : "OFF";
    readings["ch2"] = states_[1] ? "ON" : "OFF";
    readings["ch3"] = states_[2] ? "ON" : "OFF";
    readings["ch4"] = states_[3] ? "ON" : "OFF";

    JsonArray chArr = obj["channels"].to<JsonArray>();
    for (size_t i = 0; i < CHANNEL_COUNT; ++i) {
        JsonObject ch = chArr.add<JsonObject>();
        ch["channel"] = static_cast<unsigned>(i + 1);
        ch["name"] = channels_[i].name;
        ch["pin"] = channels_[i].pin;
        ch["on"] = states_[i];
    }
}

void RelayModule::formatLcdLines(String& line1, String& line2) const {
    char buf1[17];
    char buf2[17];
    snprintf(buf1, sizeof(buf1), "R1:%-3s   R2:%-3s",
             states_[0] ? "ON" : "OFF",
             states_[1] ? "ON" : "OFF");
    snprintf(buf2, sizeof(buf2), "R3:%-3s   R4:%-3s",
             states_[2] ? "ON" : "OFF",
             states_[3] ? "ON" : "OFF");
    line1 = buf1;
    line2 = buf2;
}
