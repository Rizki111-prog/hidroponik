#include "comm/wifi_link.h"

#include <algorithm>
#include <vector>
#include "config.h"

WifiLink::WifiLink(uint16_t tcpPort, const char* mdnsHost, unsigned long reconnectIntervalMs)
    : tcpPort_(tcpPort),
      mdnsHost_(mdnsHost),
      reconnectIntervalMs_(reconnectIntervalMs),
      server_(tcpPort) {
    tcpRxBuf_.reserve(256);
}

void WifiLink::loadCredentials() {
    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, true)) {
        ssid_ = prefs.getString("ssid", "");
        password_ = prefs.getString("password", "");
        prefs.end();
    } else {
        ssid_ = "";
        password_ = "";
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

void WifiLink::startNetworkServices() {
    if (!serverRunning_) {
        server_.begin(tcpPort_);
        server_.setNoDelay(true);
        serverRunning_ = true;
    }
    if (!mdnsRunning_) {
        if (MDNS.begin(mdnsHost_)) {
            MDNS.addService("hidroponik", "tcp", tcpPort_);
            mdnsRunning_ = true;
        }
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
    if (mdnsRunning_) {
        MDNS.end();
        mdnsRunning_ = false;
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
    obj["hostname"] = mdnsHost_;
    obj["mac"] = getMac();
}
