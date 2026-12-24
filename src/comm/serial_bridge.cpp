#include "comm/serial_bridge.h"

#include <cstdlib>
#include <vector>
#include "config.h"

namespace {
constexpr size_t MAX_RX_LINE_LEN = 512;
} // namespace

SerialBridge::SerialBridge(SensorManager& sensors,
                           RelayModule& relays,
                           PhModule& ph,
                           TdsModule& tds,
                           UltrasonicModule& ultrasonic,
                           BuzzerModule& buzzer,
                           LcdManager& lcd,
                           WifiLink& wifi,
                           unsigned long telemetryIntervalMs,
                           unsigned long linkTimeoutMs)
    : sensors_(sensors),
      relays_(relays),
      ph_(ph),
      tds_(tds),
      ultrasonic_(ultrasonic),
      buzzer_(buzzer),
      lcd_(lcd),
      wifi_(wifi),
      telemetryIntervalMs_(telemetryIntervalMs),
      linkTimeoutMs_(linkTimeoutMs) {
    rxBuffer_.reserve(256);
}

void SerialBridge::emitJson(const JsonDocument& doc, Channel target) const {
    String payload;
    serializeJson(doc, payload);
    if (target != Channel::Wifi) {
        Serial.println(payload);
    }
    if (target != Channel::Usb) {
        wifi_.sendLine(payload);
    }
}

void SerialBridge::fillTelemetryFields(JsonDocument& doc) const {
    doc["device"] = DEVICE_NAME;
    doc["firmware"] = FIRMWARE_VERSION;
    doc["mode"] = wifi_.hasClient() ? "usb_wifi" : "usb_serial";
    doc["uptime_sec"] = millis() / 1000UL;
    doc["free_heap"] = ESP.getFreeHeap();

    JsonObject wifiObj = doc["wifi"].to<JsonObject>();
    wifi_.appendToJson(wifiObj);

    JsonObject lcdObj = doc["lcd"].to<JsonObject>();
    lcdObj["detected"] = lcd_.isDetected();
    if (lcd_.isDetected()) {
        char addrBuf[8];
        snprintf(addrBuf, sizeof(addrBuf), "0x%02X", lcd_.getAddress());
        lcdObj["address"] = addrBuf;
    } else {
        lcdObj["address"] = nullptr;
    }
    lcdObj["backlight"] = lcd_.isBacklightOn();
    lcdObj["auto_backlight"] = lcd_.isAutoBacklight();
    lcdObj["auto_rotate"] = lcd_.isAutoRotate();
    lcdObj["page"] = lcd_.getCurrentPage();
    lcdObj["total_pages"] = sensors_.getCount() + 1;
    JsonArray pageLabels = lcdObj["pages"].to<JsonArray>();
    for (size_t i = 0; i < sensors_.getCount(); ++i) {
        SensorModule* mod = sensors_.getModule(i);
        pageLabels.add(mod != nullptr ? mod->getId() : "sensor");
    }
    pageLabels.add("status_usb");

    JsonObject buzzerObj = doc["buzzer"].to<JsonObject>();
    buzzerObj["pin"] = buzzer_.getPin();
    buzzerObj["muted"] = buzzer_.isMuted();

    doc["module_count"] = sensors_.getCount();
    JsonArray modules = doc["modules"].to<JsonArray>();
    sensors_.appendToJson(modules);
}

void SerialBridge::begin() {
    JsonDocument doc;
    doc["event"] = "boot";
    doc["device"] = DEVICE_NAME;
    doc["firmware"] = FIRMWARE_VERSION;
    doc["baud"] = SERIAL_BAUD;
    JsonObject wifiObj = doc["wifi"].to<JsonObject>();
    wifi_.appendToJson(wifiObj);
    JsonObject buzzerObj = doc["buzzer"].to<JsonObject>();
    buzzerObj["pin"] = buzzer_.getPin();
    buzzerObj["muted"] = buzzer_.isMuted();

    doc["module_count"] = sensors_.getCount();
    emitJson(doc, Channel::Both);

    sendTelemetry();
}

void SerialBridge::sendTelemetryTo(Channel target) {
    JsonDocument doc;
    doc["event"] = "telemetry";
    fillTelemetryFields(doc);
    emitJson(doc, target);
}

void SerialBridge::sendTelemetry() {
    lastTelemetryMs_ = millis();
    sendTelemetryTo(Channel::Both);
}

void SerialBridge::loop() {
    wifi_.loop();
    readIncomingSerial();
    readIncomingWifi();

    if (wifi_.consumeJustConnected()) {
        sendTelemetryTo(Channel::Wifi);
    }

    unsigned long now = millis();
    if (now - lastTelemetryMs_ >= telemetryIntervalMs_) {
        sendTelemetry();
    }

    if (pendingReboot_ && static_cast<long>(now - rebootAtMs_) >= 0) {
        Serial.flush();
        delay(50);
        ESP.restart();
    }
}

bool SerialBridge::isServerLinked() const {
    unsigned long now = millis();
    bool usbLinked = hasUsbRx_ && (now - lastUsbRxMs_) <= linkTimeoutMs_;
    bool wifiLinked = hasWifiRx_ && (now - lastWifiRxMs_) <= linkTimeoutMs_;
    return usbLinked || wifiLinked;
}

void SerialBridge::formatLcdLinkStatus(String& line1, String& line2) const {
    if (wifi_.isWifiConnected()) {
        line1 = isServerLinked() ? "Link: Server OK" : "WiFi Terhubung";
        line2 = wifi_.getIp();
    } else if (isServerLinked()) {
        line1 = "USB: Terhubung";
        line2 = "Server Linux OK";
    } else {
        line1 = "USB/WiFi Siap";
        line2 = "115200 / :8888";
    }
}

void SerialBridge::readIncomingSerial() {
    while (Serial.available() > 0) {
        char c = static_cast<char>(Serial.read());
        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            String line = rxBuffer_;
            rxBuffer_ = "";
            line.trim();
            if (line.length() > 0) {
                processLine(line, Channel::Usb);
            }
        } else {
            if (rxBuffer_.length() < MAX_RX_LINE_LEN) {
                rxBuffer_ += c;
            }
        }
    }
}

void SerialBridge::readIncomingWifi() {
    String line;
    while (wifi_.readLine(line)) {
        processLine(line, Channel::Wifi);
    }
}

void SerialBridge::processLine(const String& line, Channel replyCh) {
    unsigned long now = millis();
    if (replyCh == Channel::Usb) {
        hasUsbRx_ = true;
        lastUsbRxMs_ = now;
    } else if (replyCh == Channel::Wifi) {
        hasWifiRx_ = true;
        lastWifiRxMs_ = now;
    }

    String reqId;
    String cmd;
    String arg;

    if (line.startsWith("{")) {
        JsonDocument inDoc;
        DeserializationError err = deserializeJson(inDoc, line);
        if (err || !inDoc.is<JsonObject>()) {
            JsonDocument outDoc;
            outDoc["event"] = "response";
            outDoc["ok"] = false;
            outDoc["error"] = "Format JSON perintah tidak valid.";
            emitJson(outDoc, replyCh);
            return;
        }
        if (!inDoc["id"].isNull()) {
            reqId = inDoc["id"].as<String>();
        }
        if (!inDoc["cmd"].isNull()) {
            cmd = inDoc["cmd"].as<String>();
        }
        if (!inDoc["arg"].isNull()) {
            arg = inDoc["arg"].as<String>();
        }
    } else {
        // Fallback perintah teks langsung (mis. "relay 1 on" atau "status")
        int sp = line.indexOf(' ');
        if (sp >= 0) {
            cmd = line.substring(0, sp);
            arg = line.substring(sp + 1);
        } else {
            cmd = line;
        }
    }

    cmd.trim();
    cmd.toLowerCase();
    arg.trim();

    if (cmd.length() == 0) {
        JsonDocument outDoc;
        outDoc["event"] = "response";
        if (reqId.length() > 0) {
            outDoc["id"] = reqId;
        }
        outDoc["ok"] = false;
        outDoc["error"] = "Field 'cmd' wajib diisi.";
        emitJson(outDoc, replyCh);
        return;
    }

    executeCommand(reqId, cmd, arg, replyCh);
}

void SerialBridge::executeCommand(const String& reqId, const String& cmd, const String& arg, Channel replyCh) {
    JsonDocument doc;
    doc["event"] = "response";
    if (reqId.length() > 0) {
        doc["id"] = reqId;
    }
    doc["cmd"] = cmd;
    if (arg.length() > 0 && cmd != "wifi_cfg" && cmd != "ota_pass") {
        doc["arg"] = arg;
    }

    if (cmd == "ping") {
        doc["ok"] = true;
        doc["message"] = "pong";
        doc["uptime_sec"] = millis() / 1000UL;
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "help") {
        doc["ok"] = true;
        doc["message"] = "Daftar perintah ESP32 Hidroponik (USB Serial & WiFi TCP).";
        JsonArray list = doc["commands"].to<JsonArray>();
        list.add("ping - Cek koneksi USB/WiFi dengan ESP32");
        list.add("help - Tampilkan daftar perintah");
        list.add("status - Ambil status lengkap perangkat & semua modul");
        list.add("refresh - Paksa baca ulang semua modul sensor");
        list.add("relay <1-4|all> <on|off|toggle> - Kontrol Relay 4-Channel");
        list.add("ph_cal <7|4|10|reset> - Kalibrasi sensor pH PH-4502C");
        list.add("tds_cal <ppm|reset> - Kalibrasi sensor TDS Meter V1.0");
        list.add("tank_cfg <empty_cm full_cm|empty|full|reset> - Kalibrasi tinggi tandon HC-SR04");
        list.add("lcd_backlight [auto|on|off|toggle] - Atur lampu latar LCD (auto=HC-SR04 <=50cm)");
        list.add("lcd_msg <baris1|baris2> - Tampilkan pesan sementara di LCD");
        list.add("lcd_page [auto|next|<index>] - Kunci halaman LCD atau aktifkan rotasi otomatis");
        list.add("buzzer [test|boot|1|2|3|4|all|mute|unmute] - Tes nada atau bisukan Buzzer 12mm");
        list.add("wifi_status - Cek status koneksi WiFi & IP router ESP32");
        list.add("wifi_scan - Pindai daftar jaringan WiFi sekitar");
        list.add("wifi_cfg <ssid>|<password> - Simpan & sambungkan ESP32 ke WiFi router");
        list.add("wifi_reset - Hapus konfigurasi WiFi tersimpan di NVS");
        list.add("ota_pass <password|clear> - Atur atau hapus password upload OTA WiFi");
        list.add("i2c_scan - Pindai alamat perangkat pada bus I2C");
        list.add("reboot - Restart ESP32");
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "status") {
        doc["ok"] = true;
        fillTelemetryFields(doc);
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "wifi_status") {
        doc["ok"] = true;
        JsonObject wifiObj = doc["wifi"].to<JsonObject>();
        wifi_.appendToJson(wifiObj);
        doc["message"] = wifi_.isWifiConnected()
            ? String("WiFi terhubung: ") + wifi_.getIp() + " (port " + wifi_.getTcpPort() + ")"
            : (wifi_.hasCredentials() ? "WiFi dikonfigurasi, sedang menyambung..." : "WiFi belum dikonfigurasi.");
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "wifi_scan") {
        JsonArray networks = doc["networks"].to<JsonArray>();
        int count = wifi_.scanNetworks(networks);
        doc["ok"] = true;
        doc["count"] = count;
        doc["message"] = count > 0
            ? String("Ditemukan ") + count + " jaringan WiFi."
            : "Tidak ada jaringan WiFi terdeteksi.";
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "wifi_cfg") {
        // JANGAN lowercase arg karena SSID & password bersifat case-sensitive!
        String ssid;
        String password;
        int sep = arg.indexOf('|');
        if (sep >= 0) {
            ssid = arg.substring(0, sep);
            password = arg.substring(sep + 1);
        } else {
            ssid = arg;
            password = "";
        }
        ssid.trim();

        if (ssid.length() == 0 || ssid.length() > 32) {
            doc["ok"] = false;
            doc["error"] = "Format: wifi_cfg <ssid>|<password>. SSID wajib 1-32 karakter.";
            emitJson(doc, replyCh);
            return;
        }

        bool ok = wifi_.setCredentials(ssid, password);
        doc["ok"] = ok;
        JsonObject wifiObj = doc["wifi"].to<JsonObject>();
        wifi_.appendToJson(wifiObj);
        if (ok) {
            lcd_.showTemporaryMessage("WiFi Disimpan", ssid, 3000);
            doc["message"] = String("Kredensial WiFi '") + ssid + "' disimpan ke NVS. ESP32 mulai menyambung...";
        } else {
            doc["error"] = "Gagal menyimpan kredensial WiFi ke NVS.";
        }
        emitJson(doc, replyCh);
        sendTelemetry();
        return;
    }

    if (cmd == "wifi_reset") {
        wifi_.clearCredentials();
        lcd_.showTemporaryMessage("WiFi Direset", "Mode USB Only", 3000);
        doc["ok"] = true;
        JsonObject wifiObj = doc["wifi"].to<JsonObject>();
        wifi_.appendToJson(wifiObj);
        doc["message"] = "Konfigurasi WiFi dihapus dari NVS.";
        emitJson(doc, replyCh);
        sendTelemetry();
        return;
    }

    if (cmd == "ota_pass") {
        if (arg.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Format: ota_pass <password|clear>.";
            emitJson(doc, replyCh);
            return;
        }
        String lower = arg;
        lower.toLowerCase();
        String newPass = (lower == "clear" || lower == "none" || lower == "reset") ? "" : arg;
        bool ok = wifi_.setOtaPassword(newPass);
        doc["ok"] = ok;
        doc["ota_protected"] = wifi_.hasOtaPassword();
        doc["message"] = ok
            ? (newPass.length() > 0
                   ? "Password OTA berhasil disimpan ke NVS."
                   : "Password OTA dihapus (mode tanpa password).")
            : "Gagal menyimpan password OTA (maks. 64 karakter).";
        emitJson(doc, replyCh);
        sendTelemetry();
        return;
    }

    if (cmd == "refresh") {
        bool ok = sensors_.forceReadAll();
        doc["ok"] = ok;
        doc["message"] = ok
            ? "Pembacaan sensor diperbarui."
            : "Sebagian sensor belum merespons (cek kabel atau jeda min. 2 detik DHT22).";
        JsonArray modules = doc["modules"].to<JsonArray>();
        sensors_.appendToJson(modules);
        emitJson(doc, replyCh);
        sendTelemetry();
        return;
    }

    if (cmd == "relay") {
        String cleaned = arg;
        cleaned.replace(':', ' ');
        cleaned.replace(',', ' ');
        cleaned.trim();

        int spaceIdx = cleaned.indexOf(' ');
        String target = (spaceIdx >= 0) ? cleaned.substring(0, spaceIdx) : cleaned;
        String action = (spaceIdx >= 0) ? cleaned.substring(spaceIdx + 1) : "toggle";
        target.trim();
        target.toLowerCase();
        action.trim();
        action.toLowerCase();

        if (target.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Format: relay <1-4|all> <on|off|toggle>. Contoh: '1 on' atau 'all off'.";
            emitJson(doc, replyCh);
            return;
        }

        if (target == "all") {
            if (action == "on" || action == "1" || action == "true") {
                relays_.setAll(true);
            } else if (action == "off" || action == "0" || action == "false") {
                relays_.setAll(false);
            } else {
                doc["ok"] = false;
                doc["error"] = "Untuk target 'all', aksi harus 'on' atau 'off'.";
                emitJson(doc, replyCh);
                return;
            }
            bool allOn = (action == "on" || action == "1" || action == "true");
            if (allOn) {
                buzzer_.playAllRelaysOn();
            } else {
                buzzer_.playAllRelaysOff();
            }
            lcd_.showTemporaryMessage("Semua Relay", allOn ? "Status: ON" : "Status: OFF", 3000);
            doc["ok"] = true;
            doc["target"] = "all";
            doc["state"] = allOn;
            doc["message"] = allOn ? "Semua relay ON." : "Semua relay OFF.";
            JsonObject relayObj = doc["relay"].to<JsonObject>();
            relays_.toJson(relayObj);
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }

        char* endPtr = nullptr;
        long ch = std::strtol(target.c_str(), &endPtr, 10);
        if (endPtr == target.c_str() || *endPtr != '\0' || ch < 1 ||
            ch > static_cast<long>(RelayModule::CHANNEL_COUNT)) {
            doc["ok"] = false;
            doc["error"] = "Channel relay tidak valid (gunakan 1-4 atau 'all').";
            emitJson(doc, replyCh);
            return;
        }

        size_t chNum = static_cast<size_t>(ch);
        bool wasOn = relays_.getChannelState(chNum);
        bool ok = false;
        if (action == "on" || action == "1" || action == "true") {
            ok = relays_.setChannel(chNum, true);
        } else if (action == "off" || action == "0" || action == "false") {
            ok = relays_.setChannel(chNum, false);
        } else if (action == "" || action == "toggle") {
            ok = relays_.toggleChannel(chNum);
        } else {
            doc["ok"] = false;
            doc["error"] = "Aksi relay harus 'on', 'off', atau 'toggle'.";
            emitJson(doc, replyCh);
            return;
        }

        bool newState = relays_.getChannelState(chNum);
        if (ok && newState != wasOn) {
            if (newState) {
                buzzer_.playRelayOn(chNum);
            } else {
                buzzer_.playRelayOff(chNum);
            }
        }
        lcd_.showTemporaryMessage(
            String("R") + chNum + (newState ? " ON" : " OFF"),
            relays_.getChannelName(chNum),
            3000);
        doc["ok"] = ok;
        doc["channel"] = static_cast<unsigned>(chNum);
        doc["name"] = relays_.getChannelName(chNum);
        doc["pin"] = relays_.getChannelPin(chNum);
        doc["on"] = newState;
        doc["message"] = String("Relay CH") + chNum + " (" + relays_.getChannelName(chNum) + ") -> " +
                         (newState ? "ON" : "OFF");
        emitJson(doc, replyCh);
        sendTelemetry();
        return;
    }

    if (cmd == "ph_cal") {
        String mode = arg;
        mode.toLowerCase();
        if (mode.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Format: ph_cal <7|4|10|reset>. Celupkan probe ke larutan buffer terlebih dahulu.";
            emitJson(doc, replyCh);
            return;
        }
        if (mode == "reset") {
            ph_.resetCalibration();
            doc["ok"] = true;
            doc["message"] = "Kalibrasi pH direset ke nilai default.";
            JsonObject phObj = doc["ph"].to<JsonObject>();
            ph_.toJson(phObj);
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }

        char* endPtr = nullptr;
        float refPh = std::strtof(mode.c_str(), &endPtr);
        if (endPtr == mode.c_str() || *endPtr != '\0' || refPh < 1.0f || refPh > 13.0f) {
            doc["ok"] = false;
            doc["error"] = "Nilai buffer pH harus antara 1.0 - 13.0 (contoh: 7, 4, 10) atau 'reset'.";
            emitJson(doc, replyCh);
            return;
        }

        bool ok = ph_.calibratePoint(refPh);
        doc["ok"] = ok;
        doc["reference_ph"] = refPh;
        doc["message"] = ok
            ? String("Kalibrasi pH ") + String(refPh, 2) + " berhasil disimpan ke NVS."
            : "Kalibrasi gagal: tegangan probe tidak wajar untuk buffer tersebut. Cek kabel/probe.";
        JsonObject phObj = doc["ph"].to<JsonObject>();
        ph_.toJson(phObj);
        emitJson(doc, replyCh);
        if (ok) {
            sendTelemetry();
        }
        return;
    }

    if (cmd == "tds_cal") {
        String mode = arg;
        mode.toLowerCase();
        if (mode.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Format: tds_cal <ppm|reset>. Contoh: 'tds_cal 1000' atau 'tds_cal reset'.";
            emitJson(doc, replyCh);
            return;
        }
        if (mode == "reset") {
            tds_.resetCalibration();
            lcd_.showTemporaryMessage("TDS Cal Reset", "k_factor = 1.00", 3000);
            doc["ok"] = true;
            doc["message"] = "Kalibrasi TDS direset ke default (k_factor = 1.000).";
            JsonObject tdsObj = doc["tds"].to<JsonObject>();
            tds_.toJson(tdsObj);
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }

        char* endPtr = nullptr;
        float refPpm = std::strtof(mode.c_str(), &endPtr);
        if (endPtr == mode.c_str() || *endPtr != '\0' || refPpm < 50.0f || refPpm > 5000.0f) {
            doc["ok"] = false;
            doc["error"] = "Nilai larutan standar TDS harus 50 - 5000 ppm (mis. 342, 707, 1000) atau 'reset'.";
            emitJson(doc, replyCh);
            return;
        }

        bool ok = tds_.calibratePpm(refPpm);
        doc["ok"] = ok;
        doc["reference_ppm"] = refPpm;
        doc["message"] = ok
            ? String("Kalibrasi TDS ") + String(refPpm, 0) + " ppm berhasil disimpan ke NVS."
            : "Kalibrasi TDS gagal: tegangan probe tidak wajar. Cek probe/kabel.";
        if (ok) {
            lcd_.showTemporaryMessage(
                "TDS Cal OK",
                String(refPpm, 0) + " ppm (k=" + String(tds_.getKFactor(), 2) + ")",
                3000);
        }
        JsonObject tdsObj = doc["tds"].to<JsonObject>();
        tds_.toJson(tdsObj);
        emitJson(doc, replyCh);
        if (ok) {
            sendTelemetry();
        }
        return;
    }

    if (cmd == "tank_cfg") {
        String mode = arg;
        mode.trim();
        mode.toLowerCase();
        if (mode.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Format: tank_cfg <empty_cm full_cm|empty|full|reset>.";
            emitJson(doc, replyCh);
            return;
        }

        if (mode == "reset") {
            ultrasonic_.resetTankConfig();
            lcd_.showTemporaryMessage("Tandon Reset", "Default 40/5 cm", 3000);
            doc["ok"] = true;
            doc["message"] = "Konfigurasi tinggi tandon direset ke nilai default.";
            JsonObject modObj = doc["hcsr04"].to<JsonObject>();
            ultrasonic_.toJson(modObj);
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }

        if (mode == "empty") {
            bool ok = ultrasonic_.calibrateEmptyFromCurrent();
            doc["ok"] = ok;
            doc["message"] = ok
                ? String("Tandon KOSONG dikalibrasi: ") + String(ultrasonic_.getEmptyCm(), 1) + " cm"
                : "Gagal kalibrasi KOSONG (sensor belum terbaca atau jarak tidak valid).";
            if (ok) {
                lcd_.showTemporaryMessage(
                    "Set Kosong OK",
                    String(ultrasonic_.getEmptyCm(), 1) + " cm",
                    3000);
            }
            JsonObject modObj = doc["hcsr04"].to<JsonObject>();
            ultrasonic_.toJson(modObj);
            emitJson(doc, replyCh);
            if (ok) {
                sendTelemetry();
            }
            return;
        }

        if (mode == "full") {
            bool ok = ultrasonic_.calibrateFullFromCurrent();
            doc["ok"] = ok;
            doc["message"] = ok
                ? String("Tandon PENUH dikalibrasi: ") + String(ultrasonic_.getFullCm(), 1) + " cm"
                : "Gagal kalibrasi PENUH (sensor belum terbaca atau jarak tidak valid).";
            if (ok) {
                lcd_.showTemporaryMessage(
                    "Set Penuh OK",
                    String(ultrasonic_.getFullCm(), 1) + " cm",
                    3000);
            }
            JsonObject modObj = doc["hcsr04"].to<JsonObject>();
            ultrasonic_.toJson(modObj);
            emitJson(doc, replyCh);
            if (ok) {
                sendTelemetry();
            }
            return;
        }

        // Parse dua angka: "<empty_cm> <full_cm>" atau "<empty_cm>,<full_cm>"
        String cleaned = mode;
        cleaned.replace(',', ' ');
        cleaned.trim();
        int sp = cleaned.indexOf(' ');
        if (sp < 0) {
            doc["ok"] = false;
            doc["error"] = "Format: tank_cfg <empty_cm full_cm|empty|full|reset>. Contoh: '45 6'.";
            emitJson(doc, replyCh);
            return;
        }
        String emptyStr = cleaned.substring(0, sp);
        String fullStr = cleaned.substring(sp + 1);
        emptyStr.trim();
        fullStr.trim();

        char* end1 = nullptr;
        char* end2 = nullptr;
        float emptyCm = std::strtof(emptyStr.c_str(), &end1);
        float fullCm = std::strtof(fullStr.c_str(), &end2);
        if (end1 == emptyStr.c_str() || *end1 != '\0' ||
            end2 == fullStr.c_str() || *end2 != '\0') {
            doc["ok"] = false;
            doc["error"] = "Nilai empty_cm dan full_cm harus berupa angka (cm).";
            emitJson(doc, replyCh);
            return;
        }

        bool ok = ultrasonic_.setTankConfig(emptyCm, fullCm);
        doc["ok"] = ok;
        doc["message"] = ok
            ? String("Tandon diset: kosong=") + String(emptyCm, 1) + " cm, penuh=" + String(fullCm, 1) + " cm"
            : "Nilai tidak valid: full_cm >= 2, empty_cm <= 400, dan empty_cm > full_cm + 2.";
        if (ok) {
            char line2[17];
            snprintf(line2, sizeof(line2), "K:%.0f P:%.0f cm", emptyCm, fullCm);
            lcd_.showTemporaryMessage("Set Tandon OK", line2, 3000);
        }
        JsonObject modObj = doc["hcsr04"].to<JsonObject>();
        ultrasonic_.toJson(modObj);
        emitJson(doc, replyCh);
        if (ok) {
            sendTelemetry();
        }
        return;
    }

    if (cmd == "lcd_backlight") {
        String mode = arg;
        mode.toLowerCase();
        if (mode == "auto") {
            lcd_.setAutoBacklight(true);
            doc["ok"] = true;
            doc["backlight"] = lcd_.isBacklightOn();
            doc["auto_backlight"] = true;
            doc["detected"] = lcd_.isDetected();
            doc["message"] = "Backlight LCD mode AUTO (objek <=50cm=OFF, menjauh=ON).";
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }

        lcd_.setAutoBacklight(false);
        bool state = lcd_.isBacklightOn();
        if (mode == "on" || mode == "1" || mode == "true") {
            lcd_.setBacklight(true);
            state = true;
        } else if (mode == "off" || mode == "0" || mode == "false") {
            lcd_.setBacklight(false);
            state = false;
        } else if (mode == "" || mode == "toggle") {
            state = lcd_.toggleBacklight();
        } else {
            doc["ok"] = false;
            doc["error"] = "Argumen lcd_backlight harus 'auto', 'on', 'off', atau 'toggle'.";
            emitJson(doc, replyCh);
            return;
        }
        doc["ok"] = true;
        doc["backlight"] = state;
        doc["auto_backlight"] = false;
        doc["detected"] = lcd_.isDetected();
        doc["message"] = state ? "Backlight LCD ON (manual)." : "Backlight LCD OFF (manual).";
        emitJson(doc, replyCh);
        sendTelemetry();
        return;
    }

    if (cmd == "lcd_msg") {
        if (arg.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Argumen teks pesan LCD wajib diisi.";
            emitJson(doc, replyCh);
            return;
        }
        String line1;
        String line2;
        int sep = arg.indexOf('|');
        if (sep >= 0) {
            line1 = arg.substring(0, sep);
            line2 = arg.substring(sep + 1);
        } else {
            line1 = arg.substring(0, LCD_COLS);
            line2 = (arg.length() > LCD_COLS) ? arg.substring(LCD_COLS, LCD_COLS * 2) : "";
        }
        lcd_.showTemporaryMessage(line1, line2, LCD_MSG_DURATION_MS);
        doc["ok"] = true;
        doc["line1"] = line1.substring(0, LCD_COLS);
        doc["line2"] = line2.substring(0, LCD_COLS);
        doc["duration_ms"] = LCD_MSG_DURATION_MS;
        doc["message"] = lcd_.isDetected()
            ? "Pesan ditampilkan sementara di LCD."
            : "Perintah diterima, tetapi LCD tidak terdeteksi di I2C.";
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "lcd_page") {
        size_t totalPages = sensors_.getCount() + 1;
        String mode = arg;
        mode.toLowerCase();
        if (mode == "auto") {
            lcd_.setAutoRotate(true);
            doc["ok"] = true;
            doc["page"] = lcd_.getCurrentPage();
            doc["total_pages"] = totalPages;
            doc["auto_rotate"] = true;
            doc["message"] = "Rotasi tampilan LCD otomatis diaktifkan kembali.";
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }

        if (mode.length() == 0 || mode == "next") {
            lcd_.nextPage(totalPages);
        } else {
            char* endPtr = nullptr;
            long idx = std::strtol(mode.c_str(), &endPtr, 10);
            if (endPtr == mode.c_str() || *endPtr != '\0' || idx < 0) {
                doc["ok"] = false;
                doc["error"] = "Argumen lcd_page harus 'auto', 'next', atau angka >= 0.";
                emitJson(doc, replyCh);
                return;
            }
            lcd_.setPage(static_cast<size_t>(idx), totalPages);
        }
        doc["ok"] = true;
        doc["page"] = lcd_.getCurrentPage();
        doc["total_pages"] = totalPages;
        doc["auto_rotate"] = false;
        doc["message"] = String("Halaman LCD dikunci permanen di halaman ") + lcd_.getCurrentPage() + ".";
        emitJson(doc, replyCh);
        sendTelemetry();
        return;
    }

    if (cmd == "buzzer") {
        String mode = arg;
        mode.toLowerCase();
        if (mode == "mute" || mode == "off") {
            buzzer_.setMuted(true);
            doc["ok"] = true;
            doc["muted"] = true;
            doc["message"] = "Buzzer dibisukan (muted).";
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }
        if (mode == "unmute" || mode == "on") {
            buzzer_.setMuted(false);
            buzzer_.playTest();
            doc["ok"] = true;
            doc["muted"] = false;
            doc["message"] = "Buzzer diaktifkan kembali.";
            emitJson(doc, replyCh);
            sendTelemetry();
            return;
        }
        if (mode == "boot") {
            buzzer_.playBoot();
            doc["ok"] = true;
            doc["muted"] = buzzer_.isMuted();
            doc["message"] = "Memutar nada boot perangkat.";
            emitJson(doc, replyCh);
            return;
        }
        if (mode == "all" || mode == "all on") {
            buzzer_.playAllRelaysOn();
            doc["ok"] = true;
            doc["muted"] = buzzer_.isMuted();
            doc["message"] = "Memutar nada semua relay ON.";
            emitJson(doc, replyCh);
            return;
        }
        if (mode == "all off") {
            buzzer_.playAllRelaysOff();
            doc["ok"] = true;
            doc["muted"] = buzzer_.isMuted();
            doc["message"] = "Memutar nada semua relay OFF.";
            emitJson(doc, replyCh);
            return;
        }
        if (mode.length() >= 1 && mode[0] >= '1' && mode[0] <= '4') {
            String sub = mode.substring(1);
            sub.trim();
            size_t ch = static_cast<size_t>(mode[0] - '0');
            if (sub.length() == 0 || sub == "on") {
                buzzer_.playRelayOn(ch);
                doc["ok"] = true;
                doc["channel"] = static_cast<unsigned>(ch);
                doc["state"] = "on";
                doc["muted"] = buzzer_.isMuted();
                doc["message"] = String("Memutar nada Relay CH") + ch + " ON.";
                emitJson(doc, replyCh);
                return;
            }
            if (sub == "off") {
                buzzer_.playRelayOff(ch);
                doc["ok"] = true;
                doc["channel"] = static_cast<unsigned>(ch);
                doc["state"] = "off";
                doc["muted"] = buzzer_.isMuted();
                doc["message"] = String("Memutar nada Relay CH") + ch + " OFF.";
                emitJson(doc, replyCh);
                return;
            }
        }
        if (mode.length() == 0 || mode == "test") {
            buzzer_.playTest();
            doc["ok"] = true;
            doc["muted"] = buzzer_.isMuted();
            doc["message"] = "Memutar nada tes buzzer.";
            emitJson(doc, replyCh);
            return;
        }
        doc["ok"] = false;
        doc["error"] = "Format: buzzer [test|boot|1|2|3|4|all|mute|unmute].";
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "i2c_scan") {
        std::vector<uint8_t> addresses;
        lcd_.scanI2cBus(addresses);
        doc["ok"] = true;
        doc["count"] = addresses.size();
        JsonArray found = doc["addresses"].to<JsonArray>();
        for (uint8_t addr : addresses) {
            char buf[8];
            snprintf(buf, sizeof(buf), "0x%02X", addr);
            found.add(buf);
        }
        doc["message"] = addresses.empty()
            ? "Tidak ada perangkat I2C ditemukan."
            : "Pemindaian bus I2C selesai.";
        emitJson(doc, replyCh);
        return;
    }

    if (cmd == "reboot") {
        pendingReboot_ = true;
        rebootAtMs_ = millis() + 300;
        doc["ok"] = true;
        doc["message"] = "ESP32 akan restart segera.";
        emitJson(doc, replyCh);
        return;
    }

    doc["ok"] = false;
    doc["error"] = String("Perintah tidak dikenal: '") + cmd + "'. Gunakan cmd='help'.";
    emitJson(doc, replyCh);
}
