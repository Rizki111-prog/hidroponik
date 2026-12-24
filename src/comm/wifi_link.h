#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <functional>

/**
 * Mengelola koneksi WiFi Station (STA) ke router lokal + TCP NDJSON server
 * (port 8888) + mDNS (hidroponik.local) + ArduinoOTA (port 3232) sehingga
 * server web Linux dapat terhubung via IP dan firmware bisa di-upload lewat WiFi.
 */
class WifiLink {
public:
    using OtaDisplayCallback = std::function<void(const String& line1, const String& line2)>;

    WifiLink(uint16_t tcpPort,
             uint16_t otaPort,
             const char* mdnsHost,
             unsigned long reconnectIntervalMs);

    void setOtaDisplayCallback(OtaDisplayCallback cb);

    void begin();
    void loop();

    bool consumeJustConnected();
    bool readLine(String& outLine);
    void sendLine(const String& jsonLine);

    bool setCredentials(const String& ssid, const String& password);
    void clearCredentials();
    bool setOtaPassword(const String& password);
    int scanNetworks(JsonArray& outArray);

    bool isWifiConnected() const;
    bool hasClient() const;
    bool hasCredentials() const;
    bool isOtaReady() const;
    bool hasOtaPassword() const;
    String getSsid() const;
    String getIp() const;
    int32_t getRssi() const;
    uint16_t getTcpPort() const;
    uint16_t getOtaPort() const;
    const char* getHostname() const;
    String getMac() const;

    void appendToJson(JsonObject& obj) const;

private:
    void loadCredentials();
    void startNetworkServices();
    void stopNetworkServices();
    void configureOta();

    uint16_t tcpPort_;
    uint16_t otaPort_;
    const char* mdnsHost_;
    unsigned long reconnectIntervalMs_;

    String ssid_;
    String password_;
    String otaPassword_;

    WiFiServer server_;
    WiFiClient client_;
    String tcpRxBuf_;
    OtaDisplayCallback otaDisplayCb_;

    bool wasWifiConnected_ = false;
    bool serverRunning_ = false;
    bool otaRunning_ = false;
    bool justConnected_ = false;
    unsigned int lastOtaPct_ = 999;
    unsigned long lastReconnectAttemptMs_ = 0;

    static constexpr size_t MAX_TCP_RX_LINE_LEN = 512;
};
