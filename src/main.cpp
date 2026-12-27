#include <Arduino.h>
#include <WiFi.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include "ApiClientModule.h"
#include "AudioRecorderModule.h"
#include "ButtonModule.h"
#include "ModemLed.h"
#include "OledModule.h"
#include "SpeakerModule.h"
#include "WifiModule.h"

// The fixed-point Opus library uses alloca for its scratch space. There is
// exactly one codec running, on loopTask, never on a small HTTP/UI worker.
SET_LOOP_TASK_STACK_SIZE(64 * 1024);

namespace {
using Action = ApiClientModule::Action;
using Result = ApiClientModule::Result;
using oled::Screen;
// State selects what to do on a press. A failed transfer keeps its own action.
enum class State { CheckSelf, Download, Play, EmptyInbox, CheckPartner, Record, Recording, Upload };
constexpr gpio_num_t buttonPin = GPIO_NUM_33;
constexpr uint32_t idleMs = 10000;
constexpr uint32_t resultMs = 3000;
constexpr unsigned recordingMs = voice::maxSeconds * 1000;
constexpr uint64_t pollIntervalUs = 15ULL * 60 * 1000000;

// Session state lives only in ordinary RAM. A wake always checks the server
// again, even if the OLED was showing a waiting-mail envelope during sleep.
bool mailWaiting = false;
bool polling = false;

Button button(buttonPin);
AudioRecorderModule recorder(I2S_NUM_0, 14, 25, 34);
SpeakerModule speaker(I2S_NUM_1, 19, 18, 21);
ApiClientModule api;
voice::Message message;
State state = State::CheckSelf;
Screen resting = Screen::Welcome;
Result partner = Result::Error;
uint32_t lastInput = 0;
unsigned countdown = 0;

unsigned toMs(unsigned samples) {
    return (samples * 1000u + voice::sampleRate - 1) / voice::sampleRate;
}

bool pressed() {
    button.update();
    if (!button.wasPressed()) return false;
    oled::buttonPressed();
    return true;
}

// Keep polling the real button during short automatic holds. A press on an
// unfinished network step cancels it; on a completed result it can only reveal
// the next screen, never start an unseen action such as recording.
bool show(Screen screen, uint32_t elapsedMs = 0, uint32_t totalMs = 0, bool cancellable = false) {
    while (!oled::tryShow(screen, elapsedMs, totalMs)) {
        if (pressed() && cancellable) return false;
        delay(5);
    }
    return true;
}

bool networkScreen(Screen screen, uint32_t totalMs = 0) {
    return polling || show(screen, 0, totalMs, true);
}

void waitForPress(Screen screen) {
    resting = screen;
    show(screen, 0, screen == Screen::Mail ? toMs(message.samples) : 0);
}

// A new press starts a fresh check; it must never replay a completed upload.
void waitForCheck(Screen screen = Screen::Welcome) {
    state = State::CheckSelf;
    waitForPress(screen);
}

void beginDisplay() {
    polling = false;
    if (!oled::begin(buttonPin)) Serial.println("[BOOT] OLED unavailable, continuing without display");
}

// A press during a silent check takes over that same request. Only a second
// press cancels it. Never start a second inbox lookup for the same wake.
bool networkProgress(Screen screen) {
    if (!pressed()) return true;
    if (!polling) return false;
    beginDisplay();
    show(screen);
    return true;
}

bool playProgress() {
    if (pressed()) return false;
    show(Screen::Playing, toMs(speaker.playedSamples()), toMs(message.samples));
    return true;
}

bool allocateMessage() {
    if (message.data) return true;
    if (psramFound()) message.data = static_cast<uint8_t *>(ps_malloc(voice::capacity));
    const bool external = message.data != nullptr;
    if (!message.data) message.data = static_cast<uint8_t *>(
        heap_caps_malloc(voice::capacity, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!message.data) {
        Serial.println("[RAM] allocation failed");
        waitForCheck();
        return false;
    }
    Serial.printf("[RAM] audio=%u B in %s, free heap=%u, free PSRAM=%u\n",
                  unsigned(voice::capacity), external ? "PSRAM" : "internal RAM",
                  ESP.getFreeHeap(), ESP.getFreePsram());
    return true;
}

bool armButtonWake() {
    // Never enter level-triggered sleep on a still-held button.
    if (digitalRead(buttonPin) == LOW) return false;
    rtc_gpio_pullup_en(buttonPin);
    rtc_gpio_pulldown_dis(buttonPin);
    if (esp_sleep_enable_ext0_wakeup(buttonPin, 0) == ESP_OK) return true;
    Serial.println("[SLEEP] cannot arm wake pin");
    return false;
}

void sleepNow() {
    if (!armButtonWake()) {
        lastInput = millis();
        countdown = 0;
        if (!polling) waitForPress(resting);
        return;
    }
    // Wake sources are configured afresh after every deep sleep. Only the
    // button is armed while the envelope is visible.
    const bool timed = !mailWaiting && esp_sleep_enable_timer_wakeup(pollIntervalUs) == ESP_OK;
    if (!mailWaiting && !timed) Serial.println("[SLEEP] cannot arm inbox timer");
    recorder.cancel();
    api.close();
    WifiModule::disconnect();
    // Vary the sleeping icon without retaining its position across sessions.
    oled::standby(mailWaiting, uint8_t(esp_random() % 25));
    Serial.printf("[SLEEP] button armed; mail=%d timer=%d min\n", mailWaiting, timed ? 15 : 0);
    Serial.flush();
    esp_deep_sleep_start();
}

Result request(Action action) {
    const auto busy = action == Action::Upload ? Screen::Sending : Screen::Searching;
    // A previous cancellation or the silent DELETE may still own the HTTP
    // client. Encoding a new recording is independent, a new request is not.
    if (!api.ready()) {
        if (!networkScreen(busy)) return Result::Cancelled;
        const uint32_t start = millis();
        while (!api.ready()) {
            if (pressed()) return Result::Cancelled;
            if (millis() - start >= 20000) return Result::Timeout;
            delay(10);
        }
    }
    if (WiFi.status() != WL_CONNECTED) {
        if (!networkScreen(Screen::Connecting)) return Result::Cancelled;
        const auto result = WifiModule::connect([] { return networkProgress(Screen::Connecting); });
        if (result == WifiModule::Connection::Cancelled) return Result::Cancelled;
        if (result != WifiModule::Connection::Connected) return Result::Error;
    }
    if (!networkScreen(busy)) return Result::Cancelled;
    return api.run(action, message, [] { return networkProgress(Screen::Searching); });
}

void failed(Result result) {
    api.close();
    const bool draft = state == State::Upload;
    if (result == Result::Cancelled && !draft) {
        waitForCheck();
    } else if (WiFi.status() != WL_CONNECTED && result != Result::Timeout &&
               result != Result::Cancelled) {
        waitForPress(draft ? Screen::NoWifiDraft : Screen::NoWifi);
    } else {
        waitForPress(draft ? Screen::Retry : Screen::NetworkError);
    }
}

void reply(Result status) {
    if (status == Result::Full) {
        waitForCheck(Screen::Pending);
    } else if (status == Result::Empty) {
        state = State::Record;
        waitForPress(Screen::Ready);
    } else {
        failed(status); // Never mistake an unavailable inbox for an empty one.
    }
}

void advance() {
    for (;;) {
        // A timer check needs neither an audio buffer nor an active display.
        if (!polling && !allocateMessage()) return;
        switch (state) {
        case State::CheckSelf: {
            const Result r = request(Action::SelfStatus);
            if (r == Result::Full || r == Result::Empty) mailWaiting = r == Result::Full;
            if (polling) {
                sleepNow(); // Empty and failed checks also return silently to sleep.
                // Only reached on a held button or if wake-up could not be armed.
                button.begin();
                beginDisplay();
                if (!button.isPressed()) return waitForCheck();
            }
            if (r != Result::Empty && r != Result::Full) return failed(r);
            state = r == Result::Full ? State::Download : State::EmptyInbox;
            break;
        }
        case State::Download: {
            const Result r = request(Action::Download);
            // Another client may have listened since the envelope appeared.
            if (r == Result::Empty) {
                mailWaiting = false;
                state = State::EmptyInbox;
                break;
            }
            if (r == Result::Invalid) {
                // Unsupported audio is not an empty inbox. Don't play or delete it.
                state = State::CheckPartner;
                break;
            }
            if (r != Result::Ok) return failed(r);
            // Look up reply availability while the search connection is warm.
            // This must not prevent listening if the other inbox is unavailable.
            partner = request(Action::PartnerStatus);
            if (partner == Result::Cancelled) return failed(partner);
            api.close();
            if (!psramFound() && api.ready()) WifiModule::disconnect();
            if (!networkScreen(Screen::Mail, toMs(message.samples))) return failed(Result::Cancelled);
            state = State::Play;
            resting = Screen::Mail;
            return;
        }
        case State::Play:
            show(Screen::Playing, 0, toMs(message.samples));
            if (!speaker.play(message, playProgress)) {
                waitForPress(Screen::Mail); // Keep the message; replay from the start.
                return;
            }
            // Only after the last DMA samples drain. DELETE does not reference
            // message, so a press can immediately start recording the reply.
            mailWaiting = false;
            message.size = message.samples = 0;
            if (!api.deletePlayed()) Serial.println("[HTTP] could not start delete");
            state = State::CheckPartner;
            reply(partner);
            return;
        case State::EmptyInbox:
        case State::CheckPartner: {
            const Result r = request(Action::PartnerStatus);
            api.close();
            if (r == Result::Empty && !psramFound()) WifiModule::disconnect();
            // Finish both lookups under one search animation. Only a confirmed
            // empty inbox gets the status sequence, never playback or an error.
            if (state == State::EmptyInbox && (r == Result::Empty || r == Result::Full)) {
                if (!networkScreen(Screen::NoMail)) return failed(Result::Cancelled);
                if (r == Result::Empty) show(Screen::PartnerEmpty);
            }
            reply(r);
            return;
        }
        case State::Record:
            if (!recorder.start(message)) {
                Serial.println("[REC] start failed");
                waitForPress(Screen::Ready);
                return;
            }
            state = State::Recording;
            show(Screen::Recording, 0, recordingMs);
            return;
        case State::Recording: return;
        case State::Upload: {
            const Result r = request(Action::Upload);
            if (r != Result::Ok) return failed(r);
            message.size = message.samples = 0;
            api.close();
            waitForCheck(Screen::Sent);
            return;
        }
        }
    }
}

void capture(bool stop) {
    using Capture = AudioRecorderModule::Result;
    const unsigned before = recorder.seconds();
    switch (recorder.pump(stop)) {
    case Capture::Recording:
        if (recorder.seconds() != before)
            show(Screen::Recording, recorder.seconds()*1000, recordingMs);
        break;
    case Capture::Complete:
        state = State::Upload;
        advance();
        break;
    case Capture::Failed:
        Serial.println("[REC] capture failed");
        state = State::Record;
        waitForPress(Screen::Ready);
        break;
    }
}

void idle() {
    api.ready(); // Reap a finished background worker without blocking the button.
    const uint32_t elapsed = millis() - lastInput;
    // Final results go directly to sleep. Keep the button and API responsive
    // while the result is visible; lastInput also covers a missing display.
    if (resting == Screen::Sent || resting == Screen::Pending) {
        if (elapsed >= resultMs && oled::visibleFor(resultMs)) sleepNow();
        return;
    }
    if (elapsed < idleMs) return;
    const unsigned seconds = (elapsed - idleMs) / 1000;
    if (seconds >= oled::countdownSeconds) {
        sleepNow();
        return;
    }
    const unsigned remaining = oled::countdownSeconds - seconds;
    if (countdown == remaining) return;
    countdown = remaining;
    // Leave resting and state intact: one press cancels sleep, not the action.
    const auto warning = state == State::Upload ? Screen::Expiring : Screen::StandbyCountdown;
    show(warning, 0, remaining * 1000);
}
} // namespace

void setup() {
    Serial.begin(115200);
    const esp_reset_reason_t reset = esp_reset_reason();
    const esp_sleep_wakeup_cause_t wake = esp_sleep_get_wakeup_cause();
    Serial.printf("[BOOT] reset=%d wake=%d heap=%u psram=%u\n", int(reset), int(wake),
                  ESP.getFreeHeap(), ESP.getPsramSize());
    if (reset != ESP_RST_DEEPSLEEP) disableModemLed();
#ifdef LED_BUILTIN
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);
#endif
    rtc_gpio_deinit(buttonPin);
    button.begin();
    const bool timer = wake == ESP_SLEEP_WAKEUP_TIMER;
    polling = timer && !button.isPressed();
    if (!polling) beginDisplay();
    if (timer || wake == ESP_SLEEP_WAKEUP_EXT0) advance();
    else if (allocateMessage()) waitForCheck();
    lastInput = millis();
}

void loop() {
    const bool push = pressed();
    if (state == State::Recording) {
        capture(push);
        lastInput = millis();
    } else if (push) {
        if (countdown) {
            countdown = 0;
            waitForPress(resting);
        } else {
            advance();
        }
        lastInput = millis();
    } else idle();
    delay(1);
}
