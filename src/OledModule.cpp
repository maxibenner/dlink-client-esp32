#include "OledModule.h"
#include <Arduino.h>
#include <Adafruit_SSD1306.h>
#include <Wire.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <atomic>
#include <cstring>

namespace oled {
namespace {
Adafruit_SSD1306 display(128, 64, &Wire, -1);
struct Snapshot {
    View view;
    uint32_t since, pressedAt, sequence;
};
Snapshot latest{};  // Writer: loopTask. The reader always gets a copy.
bool manual = false;
constexpr uint32_t minimumVisibleMs = 2000;
// The worker timestamps the first completed transfer, not the queue write.
// Sequence numbers distinguish a quick A -> B -> A from the original A.
std::atomic<uint32_t> visibleSequence{0}, visibleSince{0};
QueueHandle_t frames = nullptr;
SemaphoreHandle_t stopped = nullptr;
int keyPin;

// A full I2C refresh takes longer than one Opus frame. Keep it off loopTask,
// coalesce intermediate updates and don't transmit unchanged animation frames.
void displayTask(void *) {
    Snapshot state;
    uint8_t next[frameBytes];
    bool first = true;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        xQueuePeek(frames, &state, portMAX_DELAY);
        if (state.view.screen == Screen::Off) {
            xSemaphoreGive(stopped);
            vTaskDelete(nullptr);
            return;
        }
        const uint32_t now = millis();
        const uint32_t tick = (now - state.since) / 100;
        const bool down = tick % 16 >= 12 || digitalRead(keyPin) == LOW ||
                          (state.pressedAt && now - state.pressedAt < 190);
        render(next, state.view, tick, down);
        if (first || std::memcmp(next, display.getBuffer(), sizeof next)) {
            std::memcpy(display.getBuffer(), next, sizeof next);
            display.display();
            if (first) Serial.println("[OLED] First frame sent");
            first = false;
        }
        if (state.sequence != visibleSequence.load()) {
            visibleSince.store(millis());
            visibleSequence.store(state.sequence);
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(100));
    }
}

bool initDisplay() {
    if (!Wire.begin(23, 22)) return false;
    Wire.setTimeOut(30);
    Wire.beginTransmission(0x3c);
    return !Wire.endTransmission() && display.begin(SSD1306_SWITCHCAPVCC, 0x3c, false, false);
}
} // namespace

bool begin(int buttonPin) {
    keyPin = buttonPin;
    if (!initDisplay()) return false;
    frames = xQueueCreate(1, sizeof(Snapshot));
    stopped = xSemaphoreCreateBinary();
    if (frames && stopped && xTaskCreate(displayTask, "oled", 4096, nullptr, 1, nullptr) == pdPASS)
        return true;
    if (frames) vQueueDelete(frames);
    if (stopped) vSemaphoreDelete(stopped);
    frames = nullptr;
    return false;
}

bool visibleFor(uint32_t durationMs) {
    if (!frames) return true;
    if (visibleSequence.load() == latest.sequence)
        return millis() - visibleSince.load() >= durationMs;
    // Bound the wait if the display worker stalls before its first transfer.
    return millis() - latest.since >= durationMs + 1000;
}

bool tryShow(Screen screen, uint32_t elapsedMs, uint32_t totalMs) {
    if (!frames) return true;
    if (latest.view.screen != screen) {
        if (!manual && latest.view.screen != Screen::Off && !visibleFor(minimumVisibleMs))
            return false;
        ++latest.sequence;
        latest.since = millis();
        Serial.printf("[OLED] screen=%u total=%lu ms\n", unsigned(screen), totalMs);
    }
    manual = false;
    latest.view = {screen, elapsedMs, totalMs};
    xQueueOverwrite(frames, &latest);
    return true;
}

void buttonPressed() {
    if (!frames) return;
    latest.pressedAt = millis();
    manual = true;
}

void standby(bool mail, uint8_t position) {
    if (frames) {
        while (!tryShow(Screen::Off)) delay(5);
        if (xSemaphoreTake(stopped, pdMS_TO_TICKS(500)) != pdTRUE) return;
    } else if (!mail || !initDisplay()) {
        // Empty timer checks leave the sleeping panel completely untouched.
        return;
    }
    if (mail) {
        display.dim(true);
        render(display.getBuffer(), {Screen::Envelope, 0, 0}, position, false);
    } else {
        // Clear display RAM while off so the last active screen can't flash
        // briefly when a later timer wake switches on the envelope.
        display.ssd1306_command(SSD1306_DISPLAYOFF);
        display.clearDisplay();
    }
    display.display();
}
} // namespace oled
