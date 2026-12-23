#pragma once

#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <memory>
#include <vector>
#include "core/sensor_manager.h"

/**
 * Pengelola LCD 1602 dengan backpack I2C (PCF8574).
 * - Auto-deteksi alamat I2C (0x27 -> 0x3F -> scan rentang PCF8574).
 * - Degradasi aman jika LCD tidak terpasang.
 * - Anti-kedip (hanya menulis jika isi baris berubah).
 * - Mendukung rotasi halaman sensor + WiFi dan pesan sementara dari web.
 */
class LcdManager {
public:
    LcdManager(uint8_t sdaPin,
               uint8_t sclPin,
               uint8_t cols,
               uint8_t rows,
               uint8_t primaryAddr,
               uint8_t fallbackAddr,
               unsigned long rotateIntervalMs);

    bool begin();
    void update(const SensorManager& sensors, const String& wifiLine1, const String& wifiLine2);

    void showLines(const String& line1, const String& line2);
    void showTemporaryMessage(const String& line1, const String& line2, unsigned long durationMs);

    void setBacklight(bool on);
    bool toggleBacklight();
    bool isBacklightOn() const;

    void setAutoBacklight(bool enabled);
    bool isAutoBacklight() const;
    void updateAutoBacklight(bool objectDetected, unsigned long holdMs);

    bool isDetected() const;
    uint8_t getAddress() const;

    void nextPage(size_t totalPages);
    void setPage(size_t page, size_t totalPages);
    void setAutoRotate(bool enabled);
    bool isAutoRotate() const;
    size_t getCurrentPage() const;

    void scanI2cBus(std::vector<uint8_t>& outAddresses) const;

private:
    bool probeAddress(uint8_t addr) const;
    uint8_t detectLcdAddress() const;
    String fitToWidth(const String& text) const;

    uint8_t sdaPin_;
    uint8_t sclPin_;
    uint8_t cols_;
    uint8_t rows_;
    uint8_t primaryAddr_;
    uint8_t fallbackAddr_;
    unsigned long rotateIntervalMs_;

    std::unique_ptr<LiquidCrystal_I2C> lcd_;
    bool detected_ = false;
    uint8_t address_ = 0;
    bool backlightOn_ = true;
    bool autoBacklight_ = true;
    bool hasSeenObject_ = false;
    unsigned long lastObjectSeenMs_ = 0;

    String lastLine1_;
    String lastLine2_;

    size_t currentPage_ = 0;
    bool autoRotate_ = true;
    unsigned long lastRotateMs_ = 0;

    bool tempMsgActive_ = false;
    unsigned long tempMsgUntilMs_ = 0;
    String tempLine1_;
    String tempLine2_;
};
