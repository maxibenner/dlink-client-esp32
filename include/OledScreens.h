#pragma once
#include <stdint.h>

namespace oled {
// Visual states, not transport operations. Search covers both the lookup and download.
enum class Screen : uint8_t {
    Off, Welcome, Connecting, NoWifi, NoWifiDraft, NetworkError, Searching,
    Mail, Playing, Ready, Recording, Sending, Retry, Sent, Pending, Expiring, Envelope,
    NoMail, PartnerEmpty, StandbyCountdown
};

constexpr unsigned countdownSeconds = 10;

struct View {
    Screen screen;
    uint32_t elapsedMs;
    uint32_t totalMs;
};

// Native SSD1306 layout: eight horizontal pages, low bit at the top. One tick = 100 ms.
constexpr unsigned frameBytes = 128 * 64 / 8;
void render(uint8_t *pixels, View view, uint32_t tick, bool pressed);
} // namespace oled
