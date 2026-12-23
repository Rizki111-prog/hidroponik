#pragma once

#include <Arduino.h>
#include "sensor_module.h"

/**
 * Modul 2: Kontrol Relay 4-Channel (SRD-05VDC-SL-C).
 * Mengimplementasikan SensorModule agar statusnya otomatis tampil di /api/status dan LCD 1602,
 * sekaligus menyediakan metode kontrol langsung per channel maupun semua channel.
 */
class RelayModule : public SensorModule {
public:
    static constexpr size_t CHANNEL_COUNT = 4;

    struct ChannelConfig {
        uint8_t pin;
        const char* name;
    };

    RelayModule(const ChannelConfig (&channels)[CHANNEL_COUNT], bool activeLow = true);

    const char* getId() const override;
    const char* getName() const override;
    bool begin() override;
    void update() override;
    bool forceRead() override;
    bool isHealthy() const override;
    void toJson(JsonObject obj) const override;
    void formatLcdLines(String& line1, String& line2) const override;

    // Kontrol relay (channel 1..4)
    bool setChannel(size_t channelNumber, bool on);
    bool toggleChannel(size_t channelNumber);
    void setAll(bool on);

    bool getChannelState(size_t channelNumber) const;
    const char* getChannelName(size_t channelNumber) const;
    uint8_t getChannelPin(size_t channelNumber) const;
    bool isActiveLow() const;

private:
    void applyHardwareState(size_t index);

    ChannelConfig channels_[CHANNEL_COUNT];
    bool states_[CHANNEL_COUNT] = {false, false, false, false};
    bool activeLow_;
    bool initialized_ = false;
    unsigned long lastChangeMs_ = 0;
};
