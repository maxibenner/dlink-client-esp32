#include "OledScreens.h"
#include "OledFont.h"
#include "OledMascot.h"
#include "OledCornerTray.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace oled {
namespace {
// No heap or I/O in the renderer; the same code runs in the native pixel tests.
const uint8_t *glyph(char16_t c) {
    switch (c) {
    case u'ä': return glyphs[95];
    case u'ö': return glyphs[96];
    case u'ü': return glyphs[97];
    case u'…': return glyphs[98];
    default: return glyphs[(c >= 32 && c <= 126 ? c : u'?') - 32];
    }
}

int columns(char16_t c) {
    if (c == u' ') return 3;
    int n = 5;
    while (n > 1 && !glyph(c)[n - 1]) --n;
    return n;
}

int width(const char16_t *text, int scale = 1, int bold = 0, int gap = 1) {
    int w = -gap;
    for (; *text; ++text) w += columns(*text) * scale + bold + gap;
    return w;
}

void clockText(char16_t *dest, unsigned seconds) {
    dest[0] = u'0' + seconds / 60;
    dest[1] = u':';
    dest[2] = u'0' + seconds / 10 % 6;
    dest[3] = u'0' + seconds % 10;
}

struct Canvas {
    uint8_t *pixels;
    uint32_t tick;
    bool down;

    void rect(int x, int y, int w, int h, bool on = true) {
        const int right = std::min(x + w, 128);
        const int bottom = std::min(y + h, 64);
        for (int j = std::max(y, 0); j < bottom; ++j) {
            uint8_t *row = pixels + (j / 8) * 128;
            const uint8_t mask = 1u << (j & 7);
            for (int i = std::max(x, 0); i < right; ++i) {
                if (on) row[i] |= mask;
                else row[i] &= ~mask;
            }
        }
    }
    void dot(int x, int y, int size = 2, bool on = true) { rect(x, y, size, size, on); }
    void rounded(int x, int y, int w, int h, int r = 2, bool on = true) {
        rect(x+r, y, w-2*r, h, on);
        rect(x, y+r, w, h-2*r, on);
        if (r > 1) rect(x+1, y+1, w-2, h-2, on);
    }
    void line(int x, int y, int a, int b, int weight, bool on = true) {
        const int n = std::max(std::abs(a-x), std::abs(b-y));
        for (int i = 0; i <= n; ++i)
            dot(x + int(std::floor(0.5f + float((a-x)*i) / n)),
                y + int(std::floor(0.5f + float((b-y)*i) / n)), weight, on);
    }
    void sparkle(int x, int y, int r) {
        rect(x-r, y, 2*r+1, 1);
        rect(x, y-r, 1, 2*r+1);
        if (r >= 3) dot(x-1, y-1, 3);
    }
    void text(const char16_t *str, int x, int y, int scale = 1, int bold = 0,
              bool on = true, int gap = 1, bool condensed = false) {
        for (; *str; ++str) {
            const auto *bits = glyph(*str);
            const int count = columns(*str);
            for (int i = 0; i < count; ++i) {
                const int dx = scale - (condensed && count >= 4 && i == count/2);
                for (int j = 0; j < 8; ++j)
                    if (bits[i] & (1u << j)) rect(x, y+j*scale, dx+bold, scale, on);
                x += dx;
            }
            x += bold + gap;
        }
    }
    void center(const char16_t *str, int y, int cx = 64, int scale = 1,
                int bold = 0, int gap = 1) {
        text(str, cx-width(str, scale, bold, gap)/2, y, scale, bold, true, gap);
    }
    void title(const char16_t *str, int y = 5, int cx = 64) {
        const int available = 2*std::min(cx, 128-cx) - 6;
        const int bold = width(str, 2, 1) <= available;
        const int gap = width(str, 2, bold, 2) <= available ? 2 : 1;
        // Long titles like “Postfach voll” lose one pixel from the middle
        // column of each wide glyph, preserving the gaps between letters.
        int w = width(str, 2, bold, gap);
        const bool condensed = w > available;
        if (condensed) {
            for (auto p = str; *p; ++p) if (columns(*p) >= 4) --w;
        }
        text(str, cx-w/2, y, 2, bold, true, gap, condensed);
    }

    // Study 05, mirrored: the beveled cap presses right into a fixed case edge.
    void key(int x, int y) {
        const int tip = x + (down ? 6 : 2), edge = x + 12;
        rect(edge, y, 2, 15, false);
        rect(tip+3, y+2, edge-tip-3, 11, false);
        rect(tip+1, y+3, 2, 9, false);
        rect(tip, y+5, 1, 5, false);
        rect(tip+4, y+3, edge-tip-5, 1);
        rect(tip+2, y+4, 2, 1);
        rect(tip+2, y+5, 1, 5);
        dot(tip+3, y+10, 1);
    }
    void action(const char16_t *label, bool compact = false) {
        const int cx = compact ? 88 : 64, y = compact ? 36 : 41;
        const int tw = width(label, 1, 1);
        const int w = std::max(compact ? 60 : 80, tw + (compact ? 28 : 31));
        const int x = cx-w/2, start = cx-(tw+21)/2;
        rect(x+4, y, w-8, 20);
        rect(x+2, y+1, w-4, 18);
        rect(x+1, y+2, w-2, 16);
        rect(x, y+4, w, 12);
        key(start, y+2);
        text(label, start+20, y+6, 1, 1, false);
    }

    template <std::size_t Rows, std::size_t Stride>
    void bitmap(int x, int y, const uint8_t (&rows)[Rows][Stride]) {
        // Write both colors so an eyelid can replace the open eye underneath.
        for (int j = 0; j < int(Rows); ++j)
            for (int i = 0; i < int(Stride * 8); ++i)
                dot(x+i, y+j, 1, rows[j][i/8] & (0x80u >> (i%8)));
    }
    void welcome() {
        constexpr int x = 2, y = 2;
        bitmap(x, y, mascot::face);
        // One 100 ms tick closed, first at 3.8 s, then every 4.3 s.
        if (tick % 43 == 38) {
            bitmap(x+11, y+28, mascot::eyelid);
            bitmap(x+30, y+28, mascot::eyelid);
        }
        title(u"Hallo!", 13, 89);
        action(u"Start", true);
    }
    void wifi(Screen screen) {
        const bool joining = screen == Screen::Connecting;
        const bool online = screen == Screen::NetworkError;
        const bool draft = screen == Screen::NoWifiDraft;
        title(joining ? u"Verbinde…" : online ? u"Netzfehler" : u"Kein WLAN");
        const auto *info = joining ? u"WLAN" : online ? u"WLAN verbunden" :
                           draft ? u"Aufnahme bereit" : u"Router prüfen";
        const int start = (128 - 25 - width(info)) / 2;
        const int x = start + 9;
        constexpr int waves[] = {1, 2, 3, 3};
        const int count = joining ? waves[tick/3 % 4] : 3;
        for (int n = 0; n < count; ++n) {
            const int r = 5 + n*4, end = (r*71+50)/100;
            for (int i = -end; i <= end; ++i)
                rect(x+i, 35-int(std::sqrt(float(r*r-i*i)) + 0.5f), 1, 2);
        }
        rounded(x-2, 33, 5, 4, 1);
        if (!joining && !online) {
            line(x-9, 21, x+6, 34, 4, false);
            line(x-8, 22, x+7, 35, 2);
        }
        text(info, start+25, 26);
        action(joining ? u"Abbruch" : draft ? u"Neu senden" : u"Nochmal");
    }
    void scan() {
        title(u"Suche Post");
        const int k = int((1-std::cos(tick*0.32f))*19 + 0.5f);
        for (int i = 0; i < 45; ++i) {
            const int h = std::max(0, 4-std::abs(i-k-3));
            rect(19+i*2, 29-h, h ? 2 : 1, 1+2*h);
        }
        action(u"Abbruch");
    }
    void standbyCountdown(unsigned seconds) {
        // Inner and outer edges of a 16-pixel crescent, one span per row.
        static constexpr uint8_t left[]  = {6,4,3,2,1,1,0,0,0,0,1,1,2,3,4,6};
        static constexpr uint8_t right[] = {7,6,5,5,4,4,4,5,5,6,8,15,14,13,12,10};
        for (int y = 0; y < 16; ++y)
            rect(9+left[y], 3+y, right[y]-left[y]+1, 1);
        sparkle(22, 6, 2);
        dot(18, 10);
        title(u"Standby", 3, 76);

        // Each solid block is one second left before sleep.
        for (unsigned i = 0; i < countdownSeconds; ++i) {
            const int x = 12 + 7*i;
            if (i < seconds) rect(x, 26, 5, 7);
            else rect(x+1, 29, 3, 1);
        }
        char16_t remaining[] = u"0:00";
        clockText(remaining, seconds);
        text(remaining, 93, 26, 1, 1);
        action(u"Wach bleiben");
    }
    void envelope() {
        // Static 20 x 14 envelope, low bit on the left. Vary its position
        // only on entry to standby, without waking to animate the OLED.
        static constexpr uint32_t rows[] = {
            0x70000, 0x7f800, 0x5ffc0, 0x4fffe, 0x67fe7, 0x79f1f, 0xfc8fe,
            0xf31fe, 0xcfe7e, 0xfff9e, 0x3ffcc, 0x01ff4, 0x000fc, 0x00008
        };
        const int x = 52 + (2 + 2*tick) % 5;
        const int y = 22 + (2 + tick + tick/5) % 5;
        for (int j = 0; j < 14; ++j)
            for (int i = 0; i < 20; ++i)
                if (rows[j] & (1u << i)) dot(x+i, y+j, 1);
    }
    void trayScene(Screen screen) {
        const bool full = screen == Screen::Pending;
        title(full ? u"Kein Platz" : u"Keine Post");
        center(screen == Screen::NoMail ? u"für dich" : u"beim Empfänger", 22, 64, 1, 1);
        bitmap(44, 32, full ? cornerTray::full : cornerTray::empty);
    }
    void mail(unsigned seconds) {
        title(u"Neue Post!");
        char16_t duration[] = u"0:00";
        clockText(duration, seconds);
        center(duration, 25, 64, 1, 1);
        constexpr int bars[] = {1,3,2,5,4,2,1};
        for (int i = 0; i < 7; ++i) {
            const int h = bars[i];
            rect(14+4*i, 28-h, 2, 2*h+1);
            rect(112-4*i, 28-h, 2, 2*h+1);
        }
        action(u"Anhören");
    }
    void timer(unsigned seconds, bool recording, unsigned total) {
        if (recording) {
            constexpr int radii[] = {1,3,3,4,4,4,3,3,1};
            for (int j = 0; j < 9; ++j) rect(7-radii[j], 6+j, 2*radii[j]+1, 1);
            if (tick%10 >= 6) rounded(5, 8, 5, 5, 1, false);
        } else {
            for (int j = 0; j < 8; ++j) {
                const int h = (7-j)*72/100;
                rect(3+j, 10-h, 1, 2*h+1);
            }
        }
        char16_t value[4];
        clockText(value, seconds);
        constexpr int positions[] = {20,30,40,53};
        for (int i = 0; i < 4; ++i) {
            const char16_t digit[] = {value[i], 0};
            center(digit, 3, positions[i], 2, 1, 2);
        }
        char16_t duration[] = u"von 0:00";
        clockText(duration+4, total);
        center(recording ? u"bis Versand" : duration, 7, 94);
    }
    void wave(View view) {
        // Short, decorative 11-pixel waveform. Only the playhead encodes time.
        constexpr uint8_t bars[] = {1,3,5,3,1,2,7,8,5,4,2,1,5,7,4,2,4,1,3,6,8,7,3,4,2,1,3,5,6,3,1,3,7,5,2,3,2,1,2};
        const bool playing = view.screen == Screen::Playing;
        const unsigned total = std::max(1u, unsigned(view.totalMs));
        const int cursor = 6 + (116*std::min(unsigned(view.elapsedMs), total) + total/2)/total;
        for (unsigned i = 0; i < sizeof(bars); ++i) {
            const int x = 6+3*i;
            const unsigned index = view.screen == Screen::Recording ? (i+tick)%sizeof(bars) : i;
            const int h = (bars[index]*6+5)/10;
            if (playing && x >= cursor) {
                for (int y = 29-h; y <= 29+h; y += 2) dot(x, y, 1);
            } else rect(x, 29-h, 2, 2*h+1);
        }
        if (playing) {
            rect(cursor-1, 23, 3, 13, false);
            rect(cursor, 23, 1, 13);
            rect(cursor-1, 23, 3, 2);
        }
    }
};
} // namespace

void render(uint8_t *pixels, View view, uint32_t tick, bool pressed) {
    std::memset(pixels, 0, frameBytes);
    Canvas c{pixels, tick, pressed};
    const unsigned total = (view.totalMs+999)/1000;
    const unsigned elapsed = view.elapsedMs/1000;
    switch (view.screen) {
    case Screen::Off: break;
    case Screen::Envelope: c.envelope(); break;
    case Screen::Welcome: c.welcome(); break;
    case Screen::Connecting: case Screen::NoWifi: case Screen::NoWifiDraft:
    case Screen::NetworkError: c.wifi(view.screen); break;
    case Screen::Searching: c.scan(); break;
    case Screen::NoMail: case Screen::PartnerEmpty: case Screen::Pending:
        c.trayScene(view.screen); break;
    case Screen::Mail: c.mail(total); break;
    case Screen::Playing:
        c.timer(elapsed, false, total); c.wave(view); c.action(u"Stopp"); break;
    case Screen::Ready:
        c.title(u"Antworten!"); c.center(u"Max. 30 Sekunden", 25); c.action(u"Aufnehmen"); break;
    case Screen::Recording:
        c.timer(total-std::min(elapsed, total), true, total); c.wave(view); c.action(u"Senden"); break;
    case Screen::Sending:
        c.title(u"Sende…", 3); c.wave(view); c.action(u"Abbruch"); break;
    case Screen::Sent:
        c.line(51, 15, 59, 23, 4); c.line(59, 23, 74, 8, 4);
        c.sparkle(40, 11, 2); c.sparkle(89, 20, 3); c.dot(44, 23); c.dot(84, 8);
        c.title(u"Gesendet!", 36); break;
    case Screen::Retry:
        c.title(u"Fehler"); c.center(u"Nicht gesendet", 25); c.action(u"Neu senden"); break;
    case Screen::StandbyCountdown: c.standbyCountdown(total); break;
    case Screen::Expiring: {
        char16_t warning[] = u"verfällt in 10 s";
        if (total < 10) {
            warning[12] = u'0' + total;
            warning[13] = u' '; warning[14] = u's'; warning[15] = 0;
        }
        c.title(u"Entwurf"); c.center(warning, 25); c.action(u"Behalten"); break;
    }
    }
}
} // namespace oled
