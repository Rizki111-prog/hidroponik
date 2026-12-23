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
                           LcdManager& lcd,
                           unsigned long telemetryIntervalMs,
                           unsigned long linkTimeoutMs)
    : sensors_(sensors),
      relays_(relays),
      ph_(ph),
      tds_(tds),
      ultrasonic_(ultrasonic),
      lcd_(lcd),
      telemetryIntervalMs_(telemetryIntervalMs),
      linkTimeoutMs_(linkTimeoutMs) {
    rxBuffer_.reserve(256);
}

void SerialBridge::emitJson(const JsonDocument& doc) const {
    serializeJson(doc, Serial);
    Serial.println();
}

void SerialBridge::fillTelemetryFields(JsonDocument& doc) const {
    doc["device"] = DEVICE_NAME;
    doc["firmware"] = FIRMWARE_VERSION;
    doc["mode"] = "usb_serial";
    doc["uptime_sec"] = millis() / 1000UL;
    doc["free_heap"] = ESP.getFreeHeap();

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
    doc["module_count"] = sensors_.getCount();
    emitJson(doc);

    sendTelemetry();
}

void SerialBridge::sendTelemetry() {
    lastTelemetryMs_ = millis();
    JsonDocument doc;
    doc["event"] = "telemetry";
    fillTelemetryFields(doc);
    emitJson(doc);
}

void SerialBridge::loop() {
    readIncomingSerial();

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
    if (!hasReceivedCommand_) {
        return false;
    }
    return (millis() - lastRxMs_) <= linkTimeoutMs_;
}

void SerialBridge::formatLcdLinkStatus(String& line1, String& line2) const {
    if (isServerLinked()) {
        line1 = "USB: Terhubung";
        line2 = "Server Linux OK";
    } else {
        line1 = "USB: Siap Kirim";
        line2 = "115200 bps JSON";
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
                processLine(line);
            }
        } else {
            if (rxBuffer_.length() < MAX_RX_LINE_LEN) {
                rxBuffer_ += c;
            }
        }
    }
}

void SerialBridge::processLine(const String& line) {
    hasReceivedCommand_ = true;
    lastRxMs_ = millis();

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
            emitJson(outDoc);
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
        emitJson(outDoc);
        return;
    }

    executeCommand(reqId, cmd, arg);
}

void SerialBridge::executeCommand(const String& reqId, const String& cmd, const String& arg) {
    JsonDocument doc;
    doc["event"] = "response";
    if (reqId.length() > 0) {
        doc["id"] = reqId;
    }
    doc["cmd"] = cmd;
    if (arg.length() > 0) {
        doc["arg"] = arg;
    }

    if (cmd == "ping") {
        doc["ok"] = true;
        doc["message"] = "pong";
        doc["uptime_sec"] = millis() / 1000UL;
        emitJson(doc);
        return;
    }

    if (cmd == "help") {
        doc["ok"] = true;
        doc["message"] = "Daftar perintah USB Serial ESP32 Hidroponik.";
        JsonArray list = doc["commands"].to<JsonArray>();
        list.add("ping - Cek koneksi USB Serial dengan ESP32");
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
        list.add("i2c_scan - Pindai alamat perangkat pada bus I2C");
        list.add("reboot - Restart ESP32");
        emitJson(doc);
        return;
    }

    if (cmd == "status") {
        doc["ok"] = true;
        fillTelemetryFields(doc);
        emitJson(doc);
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
        emitJson(doc);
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
            emitJson(doc);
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
                emitJson(doc);
                return;
            }
            bool allOn = (action == "on" || action == "1" || action == "true");
            lcd_.showTemporaryMessage("Semua Relay", allOn ? "Status: ON" : "Status: OFF", 3000);
            doc["ok"] = true;
            doc["target"] = "all";
            doc["state"] = allOn;
            doc["message"] = allOn ? "Semua relay ON." : "Semua relay OFF.";
            JsonObject relayObj = doc["relay"].to<JsonObject>();
            relays_.toJson(relayObj);
            emitJson(doc);
            sendTelemetry();
            return;
        }

        char* endPtr = nullptr;
        long ch = std::strtol(target.c_str(), &endPtr, 10);
        if (endPtr == target.c_str() || *endPtr != '\0' || ch < 1 ||
            ch > static_cast<long>(RelayModule::CHANNEL_COUNT)) {
            doc["ok"] = false;
            doc["error"] = "Channel relay tidak valid (gunakan 1-4 atau 'all').";
            emitJson(doc);
            return;
        }

        size_t chNum = static_cast<size_t>(ch);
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
            emitJson(doc);
            return;
        }

        bool newState = relays_.getChannelState(chNum);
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
        emitJson(doc);
        sendTelemetry();
        return;
    }

    if (cmd == "ph_cal") {
        String mode = arg;
        mode.toLowerCase();
        if (mode.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Format: ph_cal <7|4|10|reset>. Celupkan probe ke larutan buffer terlebih dahulu.";
            emitJson(doc);
            return;
        }
        if (mode == "reset") {
            ph_.resetCalibration();
            doc["ok"] = true;
            doc["message"] = "Kalibrasi pH direset ke nilai default.";
            JsonObject phObj = doc["ph"].to<JsonObject>();
            ph_.toJson(phObj);
            emitJson(doc);
            sendTelemetry();
            return;
        }

        char* endPtr = nullptr;
        float refPh = std::strtof(mode.c_str(), &endPtr);
        if (endPtr == mode.c_str() || *endPtr != '\0' || refPh < 1.0f || refPh > 13.0f) {
            doc["ok"] = false;
            doc["error"] = "Nilai buffer pH harus antara 1.0 - 13.0 (contoh: 7, 4, 10) atau 'reset'.";
            emitJson(doc);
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
        emitJson(doc);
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
            emitJson(doc);
            return;
        }
        if (mode == "reset") {
            tds_.resetCalibration();
            lcd_.showTemporaryMessage("TDS Cal Reset", "k_factor = 1.00", 3000);
            doc["ok"] = true;
            doc["message"] = "Kalibrasi TDS direset ke default (k_factor = 1.000).";
            JsonObject tdsObj = doc["tds"].to<JsonObject>();
            tds_.toJson(tdsObj);
            emitJson(doc);
            sendTelemetry();
            return;
        }

        char* endPtr = nullptr;
        float refPpm = std::strtof(mode.c_str(), &endPtr);
        if (endPtr == mode.c_str() || *endPtr != '\0' || refPpm < 50.0f || refPpm > 5000.0f) {
            doc["ok"] = false;
            doc["error"] = "Nilai larutan standar TDS harus 50 - 5000 ppm (mis. 342, 707, 1000) atau 'reset'.";
            emitJson(doc);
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
        emitJson(doc);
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
            emitJson(doc);
            return;
        }

        if (mode == "reset") {
            ultrasonic_.resetTankConfig();
            lcd_.showTemporaryMessage("Tandon Reset", "Default 40/5 cm", 3000);
            doc["ok"] = true;
            doc["message"] = "Konfigurasi tinggi tandon direset ke nilai default.";
            JsonObject modObj = doc["hcsr04"].to<JsonObject>();
            ultrasonic_.toJson(modObj);
            emitJson(doc);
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
            emitJson(doc);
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
            emitJson(doc);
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
            emitJson(doc);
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
            emitJson(doc);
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
        emitJson(doc);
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
            emitJson(doc);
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
            emitJson(doc);
            return;
        }
        doc["ok"] = true;
        doc["backlight"] = state;
        doc["auto_backlight"] = false;
        doc["detected"] = lcd_.isDetected();
        doc["message"] = state ? "Backlight LCD ON (manual)." : "Backlight LCD OFF (manual).";
        emitJson(doc);
        sendTelemetry();
        return;
    }

    if (cmd == "lcd_msg") {
        if (arg.length() == 0) {
            doc["ok"] = false;
            doc["error"] = "Argumen teks pesan LCD wajib diisi.";
            emitJson(doc);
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
        emitJson(doc);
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
            emitJson(doc);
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
                emitJson(doc);
                return;
            }
            lcd_.setPage(static_cast<size_t>(idx), totalPages);
        }
        doc["ok"] = true;
        doc["page"] = lcd_.getCurrentPage();
        doc["total_pages"] = totalPages;
        doc["auto_rotate"] = false;
        doc["message"] = String("Halaman LCD dikunci permanen di halaman ") + lcd_.getCurrentPage() + ".";
        emitJson(doc);
        sendTelemetry();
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
        emitJson(doc);
        return;
    }

    if (cmd == "reboot") {
        pendingReboot_ = true;
        rebootAtMs_ = millis() + 300;
        doc["ok"] = true;
        doc["message"] = "ESP32 akan restart segera.";
        emitJson(doc);
        return;
    }

    doc["ok"] = false;
    doc["error"] = String("Perintah tidak dikenal: '") + cmd + "'. Gunakan cmd='help'.";
    emitJson(doc);
}
