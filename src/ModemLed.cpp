#include "ModemLed.h"
#include <Arduino.h>
#include <cstring>

namespace {
// LilyGO T-Call SIM800L. Use only UART1; GPIO23 also carries OLED data.
constexpr int modemRx = 26, modemTx = 27;

bool command(const char *text, const char *expected = "OK") {
    Serial1.println(text);
    const uint32_t start = millis();
    char line[32];
    size_t n = 0;
    while (millis() - start < 400) {
        const int c = Serial1.read();
        if (c < 0) {
            delay(5);
        } else if (c == '\n' || c == '\r') {
            line[n] = 0;
            if (!strcmp(line, expected)) return true;
            if (!strcmp(line, "ERROR") || !strcmp(line, "OK")) return false;
            n = 0; // Ignore command echoes and unsolicited modem messages.
        } else if (n < sizeof(line) - 1) {
            line[n++] = char(c);
        }
    }
    return false;
}

void ledTask(void *) {
    // Try the T-Call default first and again after the modem has had time to
    // start. A fixed-rate SIM800 may not use automatic baud detection.
    constexpr unsigned rates[] = {115200, 9600, 57600, 38400, 19200, 4800, 2400, 115200};
    Serial1.begin(rates[0], SERIAL_8N1, modemRx, modemTx);
    bool answered = false;
    for (unsigned rate : rates) {
        Serial1.updateBaudRate(rate);
        if (!command("AT") && !command("AT")) continue;
        answered = true;
        const char *status;
        if (!command("AT+CNETLIGHT=0")) status = "LED command not acknowledged";
        else if (command("AT+CNETLIGHT?", "+CNETLIGHT: 0")) status = "NETLIGHT off (verified)";
        else status = "LED command accepted, off state unconfirmed";
        Serial.printf("[MODEM] %s at %u baud\n", status, rate);
        break;
    }
    if (!answered) Serial.println("[MODEM] no modem response at any configured baud rate");
    Serial1.end();
    vTaskDelete(nullptr);
}
} // namespace

void disableModemLed() {
    if (xTaskCreate(ledTask, "netlight", 4096, nullptr, 1, nullptr) != pdPASS)
        Serial.println("[MODEM] LED task unavailable");
}
