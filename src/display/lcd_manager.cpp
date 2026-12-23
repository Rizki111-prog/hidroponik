#include "display/lcd_manager.h"

#include <Wire.h>

LcdManager::LcdManager(uint8_t sdaPin,
                       uint8_t sclPin,
                       uint8_t cols,
                       uint8_t rows,
                       uint8_t primaryAddr,
                       uint8_t fallbackAddr,
                       unsigned long rotateIntervalMs)
    : sdaPin_(sdaPin),
      sclPin_(sclPin),
      cols_(cols),
      rows_(rows),
      primaryAddr_(primaryAddr),
      fallbackAddr_(fallbackAddr),
      rotateIntervalMs_(rotateIntervalMs) {}

bool LcdManager::probeAddress(uint8_t addr) const {
    Wire.beginTransmission(addr);
    return (Wire.endTransmission() == 0);
}

uint8_t LcdManager::detectLcdAddress() const {
    if (probeAddress(primaryAddr_)) {
        return primaryAddr_;
    }
    if (probeAddress(fallbackAddr_)) {
        return fallbackAddr_;
    }
    // Rentang alamat standar IC expander PCF8574 (0x20-0x27) & PCF8574A (0x38-0x3F)
    for (uint8_t addr = 0x20; addr <= 0x27; ++addr) {
        if (probeAddress(addr)) {
            return addr;
        }
    }
    for (uint8_t addr = 0x38; addr <= 0x3F; ++addr) {
        if (probeAddress(addr)) {
            return addr;
        }
    }
    return 0;
}

bool LcdManager::begin() {
    Wire.begin(sdaPin_, sclPin_);
    Wire.setTimeOut(50);

    address_ = detectLcdAddress();
    if (address_ == 0) {
        detected_ = false;
        Serial.printf("[LCD] Tidak terdeteksi di I2C (SDA=GPIO%u, SCL=GPIO%u). Mode tanpa LCD aktif.\n",
                      sdaPin_, sclPin_);
        return false;
    }

    lcd_.reset(new LiquidCrystal_I2C(address_, cols_, rows_));
    lcd_->init();
    // Pastikan pin I2C tetap sesuai konfigurasi setelah init() library
    Wire.begin(sdaPin_, sclPin_);
    lcd_->backlight();
    lcd_->clear();

    detected_ = true;
    backlightOn_ = true;
    autoBacklight_ = true;
    autoRotate_ = true;
    hasSeenObject_ = true;
    lastObjectSeenMs_ = millis();
    lastLine1_ = "";
    lastLine2_ = "";
    lastRotateMs_ = millis();

    Serial.printf("[LCD] Terdeteksi di alamat I2C 0x%02X (SDA=GPIO%u, SCL=GPIO%u)\n",
                  address_, sdaPin_, sclPin_);
    return true;
}

String LcdManager::fitToWidth(const String& text) const {
    String out = text;
    if (out.length() > cols_) {
        out.remove(cols_);
    } else {
        while (out.length() < cols_) {
            out += ' ';
        }
    }
    return out;
}

void LcdManager::showLines(const String& line1, const String& line2) {
    if (!detected_ || !lcd_) {
        return;
    }
    String f1 = fitToWidth(line1);
    String f2 = fitToWidth(line2);
    if (f1 == lastLine1_ && f2 == lastLine2_) {
        return;
    }
    lcd_->setCursor(0, 0);
    lcd_->print(f1);
    lcd_->setCursor(0, 1);
    lcd_->print(f2);
    lastLine1_ = f1;
    lastLine2_ = f2;
}

void LcdManager::showTemporaryMessage(const String& line1, const String& line2, unsigned long durationMs) {
    tempLine1_ = line1;
    tempLine2_ = line2;
    tempMsgActive_ = true;
    tempMsgUntilMs_ = millis() + durationMs;
    showLines(tempLine1_, tempLine2_);
}

void LcdManager::update(const SensorManager& sensors, const String& wifiLine1, const String& wifiLine2) {
    if (!detected_ || !lcd_) {
        return;
    }

    unsigned long now = millis();
    if (tempMsgActive_) {
        if (static_cast<long>(now - tempMsgUntilMs_) >= 0) {
            tempMsgActive_ = false;
            lastRotateMs_ = now;
        } else {
            showLines(tempLine1_, tempLine2_);
            return;
        }
    }

    size_t sensorCount = sensors.getCount();
    size_t totalPages = sensorCount + 1; // Halaman sensor + 1 halaman status USB

    if (autoRotate_ && (now - lastRotateMs_ >= rotateIntervalMs_)) {
        lastRotateMs_ = now;
        currentPage_ = (currentPage_ + 1) % totalPages;
    }

    if (currentPage_ >= totalPages) {
        currentPage_ = 0;
    }

    String line1;
    String line2;
    if (currentPage_ < sensorCount) {
        SensorModule* mod = sensors.getModule(currentPage_);
        if (mod != nullptr) {
            mod->formatLcdLines(line1, line2);
        } else {
            line1 = wifiLine1;
            line2 = wifiLine2;
        }
    } else {
        line1 = wifiLine1;
        line2 = wifiLine2;
    }

    showLines(line1, line2);
}

void LcdManager::setBacklight(bool on) {
    if (detected_ && lcd_ && on == backlightOn_) {
        return;
    }
    backlightOn_ = on;
    if (!detected_ || !lcd_) {
        return;
    }
    if (backlightOn_) {
        lcd_->backlight();
    } else {
        lcd_->noBacklight();
    }
}

void LcdManager::setAutoBacklight(bool enabled) {
    autoBacklight_ = enabled;
    if (autoBacklight_) {
        hasSeenObject_ = true;
        lastObjectSeenMs_ = millis();
    }
}

bool LcdManager::isAutoBacklight() const {
    return autoBacklight_;
}

void LcdManager::updateAutoBacklight(bool objectDetected, unsigned long holdMs) {
    if (!autoBacklight_ || !detected_ || !lcd_) {
        return;
    }
    unsigned long now = millis();
    if (objectDetected) {
        hasSeenObject_ = true;
        lastObjectSeenMs_ = now;
        setBacklight(false);
    } else if (!hasSeenObject_ || (now - lastObjectSeenMs_ >= holdMs)) {
        setBacklight(true);
    }
}

bool LcdManager::toggleBacklight() {
    setBacklight(!backlightOn_);
    return backlightOn_;
}

bool LcdManager::isBacklightOn() const {
    return backlightOn_;
}

bool LcdManager::isDetected() const {
    return detected_;
}

uint8_t LcdManager::getAddress() const {
    return address_;
}

void LcdManager::nextPage(size_t totalPages) {
    if (totalPages == 0) {
        return;
    }
    tempMsgActive_ = false;
    autoRotate_ = false;
    currentPage_ = (currentPage_ + 1) % totalPages;
    lastRotateMs_ = millis();
}

void LcdManager::setPage(size_t page, size_t totalPages) {
    if (totalPages == 0) {
        return;
    }
    tempMsgActive_ = false;
    autoRotate_ = false;
    currentPage_ = page % totalPages;
    lastRotateMs_ = millis();
}

void LcdManager::setAutoRotate(bool enabled) {
    autoRotate_ = enabled;
    lastRotateMs_ = millis();
}

bool LcdManager::isAutoRotate() const {
    return autoRotate_;
}

size_t LcdManager::getCurrentPage() const {
    return currentPage_;
}

void LcdManager::scanI2cBus(std::vector<uint8_t>& outAddresses) const {
    outAddresses.clear();
    Wire.begin(sdaPin_, sclPin_);
    for (uint8_t addr = 0x03; addr <= 0x77; ++addr) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            outAddresses.push_back(addr);
        }
    }
}
