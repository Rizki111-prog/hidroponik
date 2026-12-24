#include <Arduino.h>

#include "comm/serial_bridge.h"
#include "config.h"
#include "core/sensor_manager.h"
#include "display/lcd_manager.h"
#include "comm/wifi_link.h"
#include "modules/buzzer_module.h"
#include "modules/dht22_module.h"
#include "modules/ds18b20_module.h"
#include "modules/ph_module.h"
#include "modules/relay_module.h"
#include "modules/tds_module.h"
#include "modules/ultrasonic_module.h"

// =============================================================================
// Komponen Utama ESP32 (Hardware Controller via USB Serial — Tanpa WiFi/Web)
// =============================================================================
SensorManager sensorManager;
Dht22Module dht22Module(PIN_DHT22, DHT_READ_INTERVAL_MS);
Ds18b20Module ds18b20Module(PIN_DS18B20, DS18B20_READ_INTERVAL_MS);
PhModule phModule(
    PIN_PH_SENSOR,
    PH_READ_INTERVAL_MS,
    PH_VOLTAGE_DIVIDER_RATIO,
    PH_DEFAULT_V_AT_7,
    PH_DEFAULT_VOLTS_PER_PH);
TdsModule tdsModule(
    PIN_TDS_SENSOR,
    TDS_READ_INTERVAL_MS,
    TDS_DEFAULT_K_FACTOR,
    TDS_DEFAULT_TEMP_C);
UltrasonicModule ultrasonicModule(
    PIN_ULTRASONIC_TRIG,
    PIN_ULTRASONIC_ECHO,
    ULTRASONIC_READ_INTERVAL_MS,
    TANK_DEFAULT_EMPTY_CM,
    TANK_DEFAULT_FULL_CM,
    ULTRASONIC_PRESENCE_CM);

constexpr RelayModule::ChannelConfig RELAY_CHANNELS[RelayModule::CHANNEL_COUNT] = {
    {PIN_RELAY_1, RELAY_NAME_1},
    {PIN_RELAY_2, RELAY_NAME_2},
    {PIN_RELAY_3, RELAY_NAME_3},
    {PIN_RELAY_4, RELAY_NAME_4},
};
RelayModule relayModule(RELAY_CHANNELS, RELAY_ACTIVE_LOW);
BuzzerModule buzzerModule(PIN_BUZZER);

LcdManager lcdManager(
    PIN_I2C_SDA,
    PIN_I2C_SCL,
    LCD_COLS,
    LCD_ROWS,
    LCD_I2C_ADDR_PRIMARY,
    LCD_I2C_ADDR_FALLBACK,
    LCD_ROTATE_INTERVAL_MS);

WifiLink wifiLink(WIFI_TCP_PORT, OTA_PORT, WIFI_MDNS_HOST, WIFI_RECONNECT_INTERVAL_MS);

SerialBridge serialBridge(
    sensorManager,
    relayModule,
    phModule,
    tdsModule,
    ultrasonicModule,
    buzzerModule,
    lcdManager,
    wifiLink,
    TELEMETRY_INTERVAL_MS,
    SERVER_LINK_TIMEOUT_MS);

void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(200);

    // 1. Inisialisasi Buzzer & LCD 1602 I2C
    buzzerModule.begin();
    lcdManager.begin();
    lcdManager.showLines("Hidroponik ESP32", "Mode USB Serial");

    // 2. Daftarkan dan inisialisasi modul sensor & aktuator
    sensorManager.registerModule(&dht22Module);
    sensorManager.registerModule(&ds18b20Module);
    sensorManager.registerModule(&phModule);
    sensorManager.registerModule(&tdsModule);
    sensorManager.registerModule(&ultrasonicModule);
    sensorManager.registerModule(&relayModule);
    sensorManager.beginAll();
    if (ds18b20Module.isHealthy()) {
        tdsModule.setWaterTemperature(ds18b20Module.getWaterTempC());
        tdsModule.forceRead();
    }

    // 3. Mulai WiFi Station + TCP server + ArduinoOTA (jika kredensial tersimpan di NVS)
    wifiLink.setOtaDisplayCallback([](const String& l1, const String& l2) {
        lcdManager.showLines(l1, l2);
    });
    wifiLink.begin();

    // 4. Mulai protokol komunikasi NDJSON ke server Linux (USB Serial & WiFi TCP)
    serialBridge.begin();
    buzzerModule.playBoot();
    lcdManager.showTemporaryMessage("Hidroponik v0.92", "USB+WiFi+OTA OK", 2500);
}

void loop() {
    buzzerModule.update();
    if (ds18b20Module.isHealthy()) {
        tdsModule.setWaterTemperature(ds18b20Module.getWaterTempC());
    }
    sensorManager.updateAll();
    lcdManager.updateAutoBacklight(ultrasonicModule.isObjectDetected(), ULTRASONIC_PRESENCE_HOLD_MS);
    serialBridge.loop();

    String linkLine1;
    String linkLine2;
    serialBridge.formatLcdLinkStatus(linkLine1, linkLine2);
    lcdManager.update(sensorManager, linkLine1, linkLine2);
}
