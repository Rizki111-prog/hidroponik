#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>

/**
 * Mengelola koneksi WiFi Station (STA) ke router lokal + TCP NDJSON server
 * (port 8888) + mDNS (hidroponik.local) sehingga server web Linux dapat
 * terhubung ke ESP32 melalui IP router atau USB Serial secara bersamaan.
 */
class WifiLink {
public:
    WifiLink(uint16_t tcpPort, const char* mdnsHost, unsigned long reconnectIntervalMs);

    void begin();
    void loop();

    bool consumeJustConnected();
    bool readLine(String& outLine);
    void sendLine(const String& jsonLine);

    bool setCredentials(const String& ssid, const String& password);
    void clearCredentials();
    int scanNetworks(JsonArray& outArray);

    bool isWifiConnected() const;
    bool hasClient() const;
    bool hasCredentials() const;
    String getSsid() const;
    String getIp() const;
    int32_t getRssi() const;
    uint16_t getTcpPort() const;
    const char* getHostname() const;
    String getMac() const;

    void appendToJson(JsonObject& obj) const;

private:
    void loadCredentials();
    void startNetworkServices();
    void stopNetworkServices();

    uint16_t tcpPort_;
    const char* mdnsHost_;
    unsigned long reconnectIntervalMs_;

    String ssid_;
    String password_;

    WiFiServer server_;
    WiFiClient client_;
    String tcpRxBuf_;

    bool wasWifiConnected_ = false;
    bool serverRunning_ = false;
    bool mdnsRunning_ = false;
    bool justConnected_ = false;
    unsigned long lastReconnectAttemptMs_ = 0;

    static constexpr size_t MAX_TCP_RX_LINE_LEN = 512;
};
