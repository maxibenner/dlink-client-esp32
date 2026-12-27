# DLink ESP32

Wi-Fi voice messenger for a classic ESP32, INMP441, MAX98357A and 128×64 SSD1306. Messaging uses Wi-Fi only. On cold boot or reset the T-Call sends `AT+CNETLIGHT=0` over UART1 (RX26/TX27) to silence the SIM800L network LED. The `[MODEM]` line reports the result. This runs in the background, skips deep-sleep wakes and never switches modem power.

## Build and configure

1. Install PlatformIO. `pio run -e check` compiles the full firmware without credentials. **Do not flash the check environment.**
2. Copy `src/sample.secrets.h` to `src/secrets.h` and fill in the five values locally. The API host includes the scheme and optional port, without a trailing slash. Use HTTPS with a public CA in production. The two keys are the complete, URL-safe inbox IDs accepted by Phoenix. Swap them for the partner device. Never commit this file or distribute a configured firmware image.
3. Update Phoenix and both clients together. The new server rejects WAV uploads. Existing WAVs can still be played and deleted in the web client.
4. Run `pio run -e esp32dev`. Use `pio device list` to identify the board, then `pio run -e esp32dev -t upload --upload-port <port>`. No flash erase, partition change or filesystem upload is needed. View diagnostics with `pio device monitor -p <port> -b 115200`.

## Operation

Press the active-low GPIO33 side button at `Hallo!` / `Start`. An EXT0 wake connects immediately. The inverted label shows what one press does. `Kein WLAN` means the device needs to rejoin Wi-Fi; `Netzfehler` means the inbox request failed. Press to retry. `Suche Post` covers both checking and downloading.

When your inbox is empty, the device shows `Keine Post` / `für dich` above the empty “Corner view” tray for two seconds. If the recipient's inbox is also empty, `Keine Post` / `beim Empfänger` follows above the same scene for two seconds, then `Antworten!` / `Aufnehmen`. A full recipient inbox goes straight from `Keine Post` / `für dich` to `Kein Platz` / `beim Empfänger`. Neither empty-inbox screen appears after playback or during a silent timer check.

In deep sleep, GPIO33 always wakes the device. While there is no known mail, a 15-minute timer quietly checks **only** the local inbox status. The OLED stays off on an empty inbox or network failure. A button press during a check takes over the same request.

When mail is present, the OLED holds a dim envelope and the device sleeps with **only the button armed**. No more timed checks. No screen, draft, playback position or inbox result is kept across sleep. On the next button wake, the device checks the server afresh, even if an envelope was displayed. Sleeping does not delete unread messages.

`Neue Post!` shows the length of the incoming recording. `Anhören` plays it. Stopping early keeps the message and starts the next play from the beginning. Only full playback schedules a background DELETE; an unsupported message stays on the server. Reply availability is checked during search so a reply can start without waiting for DELETE. If the partner’s inbox is full, the device shows `Kein Platz` / `beim Empfänger` with a stack of papers in the tray.

At `Antworten!`, press to record. Press again to send, or wait for auto-send at 30 seconds. A failed upload stays available for `Neu senden` **in RAM only** until sleep or reset. A request may have been delivered even if the response was lost.

`Gesendet!` and `Kein Platz` stay visible for three seconds, then the device goes directly to deep sleep without the standby countdown. A press during those three seconds starts a fresh check, not a repeat upload.

After 10 seconds on other idle screens, `Standby` counts down from `0:10` to `0:01`. Press `Wach bleiben` to return to the previous screen and restart the idle timer without activating its action. Unsent drafts get the explicit `Entwurf` / `Behalten` warning instead; sleep discards the draft. Recording, playback and network operations count as activity.

The 128×64 v6 renderer uses the SSD1306 page format, a 100 ms animation tick, the blinking welcome portrait and a beveled button that presses in from the left. Automatic screen changes wait at least two seconds from the first displayed frame. Button actions and in-place updates such as the playhead do not wait. The display worker owns I²C; the audio loop only queues the latest screen. The short waveform is decorative. The playback duration comes from the validated final Ogg granule, and the playhead follows PCM samples queued to the speaker.

The INMP441 needs 32-bit I²S slots. Firmware converts each sample to signed PCM16 mono at 16 kHz, then encodes 20 ms frames with libopus. Audio payload is 12,000 bits/s CBR. A full 30-second Ogg message uses 47,464 bytes including headers, CRCs and lookahead. Both directions share a 49,152-byte buffer in PSRAM, falling back to internal RAM. There is no SPIFFS audio path. The default ESP32 partition table is unchanged.

## Verify

Host codec checks require C++11, pkg-config and libopus. The optional first argument writes a 30-second test tone; a second path tests decoding a 30-second browser recording.

```sh
c++ -std=c++11 -Iinclude src/OledScreens.cpp test/native/oled_test.cpp -o /tmp/dlink-oled-test
/tmp/dlink-oled-test
c++ -std=c++11 -Iinclude src/VoiceMessage.cpp test/native/voice_test.cpp \
  $(pkg-config --cflags --libs opus) -o /tmp/dlink-voice-test
/tmp/dlink-voice-test
```

On the device, check `[BOOT]` reset/wake reasons and PSRAM size. `[HTTP]` reports status, bytes and elapsed time (including server time); `[REC]` reports captured samples and remaining task stack. Exercise a 30-second take, a network outage and retry, interrupted playback, and idle sleep/button wake before rollout. Check `[SLEEP]` for `mail=0 timer=15 min` when empty and `mail=1 timer=0 min` with the envelope displayed.
