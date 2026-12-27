#include <Arduino.h>
#include "AudioRecorderModule.h"

bool AudioRecorderModule::start(voice::Message &message) {
    if (events_ || !encoder_.begin(message, esp_random())) return false;

    // INMP441 sends 24 significant bits in a 32-bit I²S slot. Keep 64 BCLKs
    // per LRCLK; narrow to signed PCM16 before passing samples to libopus.
    i2s_config_t cfg{};
    cfg.mode = i2s_mode_t(I2S_MODE_MASTER | I2S_MODE_RX);
    cfg.sample_rate = voice::sampleRate;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_ONLY_RIGHT; // existing board wiring/driver
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count = 10;
    cfg.dma_buf_len = voice::frameSamples;
    const i2s_pin_config_t pins{I2S_PIN_NO_CHANGE, clock_, ws_, I2S_PIN_NO_CHANGE, data_};
    if (i2s_driver_install(port_, &cfg, 16, &events_) != ESP_OK) {
        events_ = nullptr;
        encoder_.cancel();
        return false;
    }
    if (!events_ || i2s_set_pin(port_, &pins) != ESP_OK) {
        i2s_driver_uninstall(port_);
        events_ = nullptr;
        encoder_.cancel();
        return false;
    }
    started_ = millis();
    return true;
}

void AudioRecorderModule::releaseMic() {
    if (events_) i2s_driver_uninstall(port_);
    events_ = nullptr;
}

void AudioRecorderModule::cancel() {
    releaseMic();
    encoder_.cancel();
}

AudioRecorderModule::Result AudioRecorderModule::pump(bool stopRequested) {
    if (!events_) return Result::Failed;
    // Capture, encode and finish run on the same task. A stop never races DMA,
    // a file writer, or a second call to the encoder.
    const bool deadline = millis() - started_ >= voice::maxSeconds * 1000;
    if (!stopRequested && !deadline) {
        int32_t raw[voice::frameSamples];
        int16_t pcm[voice::frameSamples];
        size_t bytes = 0;
        const esp_err_t err = i2s_read(port_, raw, sizeof(raw), &bytes, pdMS_TO_TICKS(100));
        i2s_event_t event;
        bool overrun = false;
        while (xQueueReceive(events_, &event, 0) == pdTRUE) {
            if (event.type == I2S_EVENT_RX_Q_OVF || event.type == I2S_EVENT_DMA_ERROR) overrun = true;
        }
        if (err != ESP_OK || bytes != sizeof(raw) || overrun) {
            Serial.printf("[REC] I2S err=%d bytes=%u overrun=%d\n", err, unsigned(bytes), overrun);
            cancel();
            return Result::Failed;
        }
        for (size_t i = 0; i < voice::frameSamples; ++i) {
            const int32_t v = raw[i] >> 11; // retain the original microphone gain
            pcm[i] = v < -32768 ? -32768 : v > 32767 ? 32767 : int16_t(v);
        }
        if (!encoder_.push(pcm, voice::frameSamples)) {
            cancel();
            return Result::Failed;
        }
        if (encoder_.samples() < voice::maxSamples) return Result::Recording;
    }
    releaseMic();
    const bool ok = encoder_.finish();
    Serial.printf("[REC] %u PCM samples in %lu ms, stack margin %u\n",
                  encoder_.samples(), millis() - started_, unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    return ok ? Result::Complete : Result::Failed;
}
