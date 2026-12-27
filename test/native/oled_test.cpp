// Golden SSD1306 frames: v6, portrait B, left-side key, standby and Corner view.
#include "OledScreens.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace oled;

struct Sample { View view; uint32_t expected; };
static const Sample samples[] = {
    {{Screen::Welcome, 0, 0}, 0x72b8e114},
    {{Screen::Connecting, 0, 0}, 0xda68d4ff},
    {{Screen::NoWifi, 0, 0}, 0x7a1abb93},
    {{Screen::NoWifiDraft, 0, 0}, 0x6b838b29},
    {{Screen::NetworkError, 0, 0}, 0x0ed166e2},
    {{Screen::Searching, 0, 0}, 0x1ef8c65e},
    {{Screen::NoMail, 0, 0}, 0xa9db9fb8},
    {{Screen::PartnerEmpty, 0, 0}, 0xce38a009},
    {{Screen::Mail, 0, 8000}, 0x81344c85},
    {{Screen::Playing, 0, 8000}, 0x995ff382},
    {{Screen::Ready, 0, 0}, 0xf0ff6d92},
    {{Screen::Recording, 0, 30000}, 0x038c1f74},
    {{Screen::Sending, 0, 0}, 0x47b5e1a1},
    {{Screen::Retry, 0, 0}, 0xea6d85a7},
    {{Screen::Sent, 0, 0}, 0x4a639aa7},
    {{Screen::Pending, 0, 0}, 0xda1969d7},
    {{Screen::Expiring, 0, 10000}, 0x2637f078},
    {{Screen::StandbyCountdown, 0, 10000}, 0x587d1d3a},
    {{Screen::StandbyCountdown, 0, 1000}, 0x696a64e9},
    {{Screen::Envelope, 0, 0}, 0x10909731},
};

static uint32_t checksum(const uint8_t (&pixels)[frameBytes]) {
    uint32_t hash = 2166136261u;
    for (auto byte : pixels) hash = (hash ^ byte) * 16777619u;
    return hash;
}

int main() {
    uint8_t up[frameBytes], down[frameBytes];
    for (const Sample &sample : samples) {
        render(up, sample.view, 0, false);
        assert(checksum(up) == sample.expected);
        render(down, sample.view, 0, true);
        const bool actionable = sample.view.screen != Screen::Sent && sample.view.screen != Screen::Pending &&
                                sample.view.screen != Screen::Envelope && sample.view.screen != Screen::NoMail &&
                                sample.view.screen != Screen::PartnerEmpty;
        assert((std::memcmp(up, down, sizeof up) != 0) == actionable);
    }
    // The two empty states share the same tray, with distinct subtitles.
    render(up, {Screen::NoMail, 0, 0}, 0, false);
    render(down, {Screen::PartnerEmpty, 0, 0}, 0, false);
    assert(std::memcmp(up + frameBytes/2, down + frameBytes/2, frameBytes/2) == 0);
    // Hold the button pose fixed while checking both eyes and the blink cadence.
    render(up, {Screen::Welcome, 0, 0}, 0, false);
    for (unsigned tick : {38u, 81u}) {
        render(down, {Screen::Welcome, 0, 0}, tick-1, false);
        assert(std::memcmp(up, down, sizeof up) == 0);
        render(down, {Screen::Welcome, 0, 0}, tick, false);
        assert(checksum(down) == 0xb41930e4);
        render(down, {Screen::Welcome, 0, 0}, tick+1, false);
        assert(std::memcmp(up, down, sizeof up) == 0);
    }
    render(down, {Screen::Welcome, 0, 0}, 0, true);
    assert(checksum(down) == 0xcf26a6ac);
    // One segment disappears per second. The moon, heading and button stay put.
    render(up, {Screen::StandbyCountdown, 0, countdownSeconds*1000}, 0, false);
    for (unsigned left = countdownSeconds; left > 0; --left) {
        render(down, {Screen::StandbyCountdown, 0, left*1000}, 0, false);
        for (unsigned i = 0; i < countdownSeconds; ++i) {
            const bool lit = down[3*128 + 14 + i*7] & (1u << 2); // y = 26
            assert(lit == (i < left));
        }
        assert(std::memcmp(up, down, 3*128) == 0);
        assert(std::memcmp(up+5*128, down+5*128, 3*128) == 0);
    }
    render(up, {Screen::Envelope, 0, 0}, 0, false);
    render(down, {Screen::Envelope, 0, 0}, 1, false);
    assert(std::memcmp(up, down, sizeof up) != 0);
    render(up, {Screen::Off, 0, 0}, 0, false);
    for (auto byte : up) assert(byte == 0);
    render(up, {Screen::Mail, 0, 1000}, 0, false);
    render(down, {Screen::Mail, 0, 30000}, 0, false);
    assert(std::memcmp(up, down, sizeof up) != 0);
    render(up, {Screen::Playing, 3000, 8000}, 0, false);
    render(down, {Screen::Playing, 3000, 30000}, 0, false);
    assert(std::memcmp(up, down, sizeof up) != 0);
    puts("OLED: portrait B blink, left-side key, empty and full inboxes, standby countdown, envelope, button positions and variable message durations passed");
}
