#include <Arduino.h>
#include <WiFi.h>
#include "DeviceConfig.h"
#include "WifiModule.h"

WifiModule::Connection WifiModule::connect(bool (*progress)()) {
    if (WiFi.status() == WL_CONNECTED) return Connection::Connected;
    // Avoid rewriting Wi-Fi settings on every button wake.
    WiFi.persistent(false);
    if (!WiFi.mode(WIFI_STA)) return Connection::Failed;
    WiFi.setAutoReconnect(false);
    if (WiFi.getSleep() != WIFI_PS_NONE && !WiFi.setSleep(false)) Serial.println("[WIFI] modem sleep still enabled");
    const uint32_t start = millis();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) {
        const bool cancelled = !progress();
        if (cancelled || millis() - start >= 12000) {
            WiFi.disconnect();
            return cancelled ? Connection::Cancelled : Connection::Failed;
        }
        delay(25);
    }
    Serial.printf("[WIFI] connected in %lu ms, RSSI %d dBm\n", millis() - start, WiFi.RSSI());
    return Connection::Connected;
}

void WifiModule::disconnect() {
    WiFi.disconnect(true, false);
}
