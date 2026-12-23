#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "comm/wifi_link.h"
#include "core/sensor_manager.h"
#include "display/lcd_manager.h"
#include "modules/buzzer_module.h"
#include "modules/ph_module.h"
#include "modules/relay_module.h"
#include "modules/tds_module.h"
#include "modules/ultrasonic_module.h"

/**
 * Protokol komunikasi NDJSON (1 objek JSON per baris) melalui USB Serial
 * maupun WiFi TCP (port 8888) antara ESP32 dan Web Server eksternal di Linux.
 *
 * Arah ESP32 -> Server Linux:
 *   {"event":"boot", ...}
 *   {"event":"telemetry", ...}    (dikirim otomatis berkala tiap TELEMETRY_INTERVAL_MS)
 *   {"event":"response", "id":..., "ok":true/false, ...}
 *
 * Arah Server Linux -> ESP32:
 *   {"id":"1", "cmd":"relay", "arg":"1 on"}\n
 *   Atau format teks ringkas untuk tes manual: relay 1 on\n
 */
class SerialBridge {
public:
    SerialBridge(SensorManager& sensors,
                 RelayModule& relays,
                 PhModule& ph,
                 TdsModule& tds,
                 UltrasonicModule& ultrasonic,
                 BuzzerModule& buzzer,
                 LcdManager& lcd,
                 WifiLink& wifi,
                 unsigned long telemetryIntervalMs,
                 unsigned long linkTimeoutMs);

    void begin();
    void loop();

    void sendTelemetry();
    bool isServerLinked() const;
    void formatLcdLinkStatus(String& line1, String& line2) const;

private:
    enum class Channel {
        Usb,
        Wifi,
        Both,
    };

    void readIncomingSerial();
    void readIncomingWifi();
    void processLine(const String& line, Channel replyCh);
    void executeCommand(const String& reqId, const String& cmd, const String& arg, Channel replyCh);
    void fillTelemetryFields(JsonDocument& doc) const;
    void sendTelemetryTo(Channel target);
    void emitJson(const JsonDocument& doc, Channel target = Channel::Both) const;

    SensorManager& sensors_;
    RelayModule& relays_;
    PhModule& ph_;
    TdsModule& tds_;
    UltrasonicModule& ultrasonic_;
    BuzzerModule& buzzer_;
    LcdManager& lcd_;
    WifiLink& wifi_;
    unsigned long telemetryIntervalMs_;
    unsigned long linkTimeoutMs_;

    String rxBuffer_;
    unsigned long lastTelemetryMs_ = 0;
    unsigned long lastUsbRxMs_ = 0;
    bool hasUsbRx_ = false;
    unsigned long lastWifiRxMs_ = 0;
    bool hasWifiRx_ = false;

    bool pendingReboot_ = false;
    unsigned long rebootAtMs_ = 0;
};
