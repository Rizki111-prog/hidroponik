#include "comm/wifi_link.h"

#include <algorithm>
#include <vector>
#include "config.h"

WifiLink::WifiLink(uint16_t tcpPort,
                   uint16_t otaPort,
                   const char* mdnsHost,
                   unsigned long reconnectIntervalMs)
    : tcpPort_(tcpPort),
      otaPort_(otaPort),
      mdnsHost_(mdnsHost),
      reconnectIntervalMs_(reconnectIntervalMs),
      server_(tcpPort) {
    tcpRxBuf_.reserve(256);
}

void WifiLink::setOtaDisplayCallback(OtaDisplayCallback cb) {
    otaDisplayCb_ = std::move(cb);
}

void WifiLink::loadCredentials() {
    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, true)) {
        ssid_ = prefs.getString("ssid", "");
        password_ = prefs.getString("password", "");
        otaPassword_ = prefs.getString("ota_pass", "");
        prefs.end();
    } else {
        ssid_ = "";
        password_ = "";
        otaPassword_ = "";
    }
}

void WifiLink::begin() {
    loadCredentials();

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setHostname(mdnsHost_);
    WiFi.setAutoReconnect(true);

    if (ssid_.length() > 0) {
        WiFi.begin(ssid_.c_str(), password_.c_str());
        lastReconnectAttemptMs_ = millis();
    }
}

void WifiLink::configureOta() {
    ArduinoOTA.setPort(otaPort_);
    ArduinoOTA.setHostname(mdnsHost_);
    if (otaPassword_.length() > 0) {
        ArduinoOTA.setPassword(otaPassword_.c_str());
    } else {
        ArduinoOTA.setPassword(static_cast<const char*>(nullptr));
    }

    ArduinoOTA.onStart([this]() {
        lastOtaPct_ = 999;
        if (client_) {
            client_.stop();
        }
        if (otaDisplayCb_) {
            otaDisplayCb_("OTA Update...", "Jangan matikan!");
        }
    });

    ArduinoOTA.onProgress([this](unsigned int progress, unsigned int total) {
        if (total == 0) {
            return;
        }
        unsigned int pct = (progress * 100U) / total;
        if (lastOtaPct_ == 999 || pct == 100 || pct >= lastOtaPct_ + 10) {
            lastOtaPct_ = pct;
            if (otaDisplayCb_) {
                otaDisplayCb_("OTA Uploading", String("Progres: ") + pct + "%");
            }
        }
    });

    ArduinoOTA.onEnd([this]() {
        if (otaDisplayCb_) {
            otaDisplayCb_("OTA Selesai!", "Restart ESP32...");
        }
    });

    ArduinoOTA.onError([this](ota_error_t error) {
        if (otaDisplayCb_) {
            otaDisplayCb_("OTA Gagal!", String("Kode err: ") + static_cast<int>(error));
        }
    });
}

void WifiLink::startNetworkServices() {
    if (!serverRunning_) {
        server_.begin(tcpPort_);
        server_.setNoDelay(true);
        serverRunning_ = true;
    }
    if (!otaRunning_) {
        configureOta();
        ArduinoOTA.begin();
        MDNS.addService("hidroponik", "tcp", tcpPort_);
        otaRunning_ = true;
    }
}

void WifiLink::stopNetworkServices() {
    if (client_) {
        client_.stop();
    }
    tcpRxBuf_ = "";
    if (serverRunning_) {
        server_.stop();
        serverRunning_ = false;
    }
    if (otaRunning_) {
        ArduinoOTA.end();
        otaRunning_ = false;
    }
    justConnected_ = false;
}

void WifiLink::loop() {
    bool connected = (WiFi.status() == WL_CONNECTED);

    if (connected && !wasWifiConnected_) {
        startNetworkServices();
        wasWifiConnected_ = true;
    } else if (!connected && wasWifiConnected_) {
        stopNetworkServices();
        wasWifiConnected_ = false;
        lastReconnectAttemptMs_ = millis();
    }

    if (!connected) {
        if (ssid_.length() > 0 && (millis() - lastReconnectAttemptMs_) >= reconnectIntervalMs_) {
            WiFi.begin(ssid_.c_str(), password_.c_str());
            lastReconnectAttemptMs_ = millis();
        }
        return;
    }

    if (otaRunning_) {
        ArduinoOTA.handle();
    }

    if (serverRunning_) {
        WiFiClient incoming = server_.accept();
        if (incoming) {
            if (client_) {
                client_.stop();
            }
            client_ = incoming;
            client_.setNoDelay(true);
            tcpRxBuf_ = "";
            justConnected_ = true;
        }
    }

    if (client_ && !client_.connected()) {
        client_.stop();
        tcpRxBuf_ = "";
    }
}

bool WifiLink::consumeJustConnected() {
    if (justConnected_) {
        justConnected_ = false;
        return true;
    }
    return false;
}

bool WifiLink::readLine(String& outLine) {
    if (!client_ || !client_.connected()) {
        return false;
    }
    while (client_.available() > 0) {
        char c = static_cast<char>(client_.read());
        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            String line = tcpRxBuf_;
            tcpRxBuf_ = "";
            line.trim();
            if (line.length() > 0) {
                outLine = line;
                return true;
            }
        } else if (tcpRxBuf_.length() < MAX_TCP_RX_LINE_LEN) {
            tcpRxBuf_ += c;
        }
    }
    return false;
}

void WifiLink::sendLine(const String& jsonLine) {
    if (!client_ || !client_.connected()) {
        return;
    }
    client_.write(reinterpret_cast<const uint8_t*>(jsonLine.c_str()), jsonLine.length());
    client_.write('\n');
}

bool WifiLink::setCredentials(const String& ssid, const String& password) {
    String trimmedSsid = ssid;
    trimmedSsid.trim();
    if (trimmedSsid.length() == 0 || trimmedSsid.length() > 32) {
        return false;
    }

    Preferences prefs;
    if (!prefs.begin(WIFI_NVS_NAMESPACE, false)) {
        return false;
    }
    prefs.putString("ssid", trimmedSsid);
    prefs.putString("password", password);
    prefs.end();

    ssid_ = trimmedSsid;
    password_ = password;

    stopNetworkServices();
    wasWifiConnected_ = false;
    WiFi.disconnect(false);
    WiFi.begin(ssid_.c_str(), password_.c_str());
    lastReconnectAttemptMs_ = millis();
    return true;
}

void WifiLink::clearCredentials() {
    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, false)) {
        prefs.remove("ssid");
        prefs.remove("password");
        prefs.end();
    }
    ssid_ = "";
    password_ = "";

    stopNetworkServices();
    wasWifiConnected_ = false;
    WiFi.disconnect(true, false);
}

bool WifiLink::setOtaPassword(const String& password) {
    if (password.length() > 64) {
        return false;
    }
    Preferences prefs;
    if (!prefs.begin(WIFI_NVS_NAMESPACE, false)) {
        return false;
    }
    if (password.length() == 0) {
        prefs.remove("ota_pass");
    } else {
        prefs.putString("ota_pass", password);
    }
    prefs.end();

    otaPassword_ = password;
    if (otaRunning_) {
        ArduinoOTA.end();
        otaRunning_ = false;
        configureOta();
        ArduinoOTA.begin();
        MDNS.addService("hidroponik", "tcp", tcpPort_);
        otaRunning_ = true;
    }
    return true;
}

int WifiLink::scanNetworks(JsonArray& outArray) {
    struct NetInfo {
        String ssid;
        int32_t rssi;
        int32_t channel;
        bool open;
    };

    int n = WiFi.scanNetworks();
    if (n <= 0) {
        WiFi.scanDelete();
        return 0;
    }

    std::vector<NetInfo> unique;
    unique.reserve(static_cast<size_t>(n));

    for (int i = 0; i < n; ++i) {
        String s = WiFi.SSID(i);
        if (s.length() == 0) {
            continue;
        }
        int32_t rssi = WiFi.RSSI(i);
        int32_t ch = WiFi.channel(i);
        bool open = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);

        bool found = false;
        for (auto& item : unique) {
            if (item.ssid == s) {
                if (rssi > item.rssi) {
                    item.rssi = rssi;
                    item.channel = ch;
                    item.open = open;
                }
                found = true;
                break;
            }
        }
        if (!found) {
            unique.push_back(NetInfo{s, rssi, ch, open});
        }
    }
    WiFi.scanDelete();

    std::sort(unique.begin(), unique.end(), [](const NetInfo& a, const NetInfo& b) {
        return a.rssi > b.rssi;
    });

    size_t limit = unique.size() > 15 ? 15 : unique.size();
    for (size_t i = 0; i < limit; ++i) {
        JsonObject obj = outArray.add<JsonObject>();
        obj["ssid"] = unique[i].ssid;
        obj["rssi"] = unique[i].rssi;
        obj["channel"] = unique[i].channel;
        obj["open"] = unique[i].open;
    }
    return static_cast<int>(limit);
}

bool WifiLink::isWifiConnected() const {
    return WiFi.status() == WL_CONNECTED;
}

bool WifiLink::hasClient() const {
    return const_cast<WiFiClient&>(client_).connected();
}

bool WifiLink::hasCredentials() const {
    return ssid_.length() > 0;
}

bool WifiLink::isOtaReady() const {
    return otaRunning_;
}

bool WifiLink::hasOtaPassword() const {
    return otaPassword_.length() > 0;
}

String WifiLink::getSsid() const {
    return ssid_;
}

String WifiLink::getIp() const {
    if (WiFi.status() != WL_CONNECTED) {
        return "";
    }
    return WiFi.localIP().toString();
}

int32_t WifiLink::getRssi() const {
    if (WiFi.status() != WL_CONNECTED) {
        return 0;
    }
    return WiFi.RSSI();
}

uint16_t WifiLink::getTcpPort() const {
    return tcpPort_;
}

uint16_t WifiLink::getOtaPort() const {
    return otaPort_;
}

const char* WifiLink::getHostname() const {
    return mdnsHost_;
}

String WifiLink::getMac() const {
    return WiFi.macAddress();
}

void WifiLink::appendToJson(JsonObject& obj) const {
    bool connected = isWifiConnected();
    obj["configured"] = hasCredentials();
    obj["connected"] = connected;
    obj["client_connected"] = hasClient();
    obj["ssid"] = ssid_;
    obj["ip"] = connected ? getIp() : String("");
    if (connected) {
        obj["rssi"] = getRssi();
    } else {
        obj["rssi"] = nullptr;
    }
    obj["port"] = tcpPort_;
    obj["ota_ready"] = otaRunning_;
    obj["ota_port"] = otaPort_;
    obj["ota_protected"] = hasOtaPassword();
    obj["hostname"] = mdnsHost_;
    obj["mac"] = getMac();
}
