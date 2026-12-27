#include <Arduino.h>
#include "SpeakerModule.h"

namespace {
constexpr int buffers = 6;
constexpr int framesPerBuffer = 160;
}

bool SpeakerModule::start() {
    i2s_config_t cfg{};
    cfg.mode = i2s_mode_t(I2S_MODE_MASTER | I2S_MODE_TX);
    cfg.sample_rate = voice::sampleRate;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count = buffers;
    cfg.dma_buf_len = framesPerBuffer;
    cfg.tx_desc_auto_clear = true;
    const i2s_pin_config_t pins{I2S_PIN_NO_CHANGE, clock_, ws_, data_, I2S_PIN_NO_CHANGE};
    if (i2s_driver_install(port_, &cfg, 0, nullptr) != ESP_OK) return false;
    if (i2s_set_pin(port_, &pins) != ESP_OK || i2s_zero_dma_buffer(port_) != ESP_OK) {
        i2s_driver_uninstall(port_);
        return false;
    }
    return true;
}

bool SpeakerModule::write(const int16_t *mono, size_t count) {
    if (count > voice::frameSamples || (progress_ && !progress_())) return false;
    int16_t stereo[2 * voice::frameSamples];
    for (size_t i = 0; i < count; ++i) stereo[2*i] = stereo[2*i + 1] = mono[i];
    const size_t bytes = count * 2 * sizeof(int16_t);
    size_t written = 0;
    if (i2s_write(port_, stereo, bytes, &written, pdMS_TO_TICKS(150)) != ESP_OK || written != bytes)
        return false;
    if (progress_) queued_ += count;
    return true;
}

unsigned SpeakerModule::playedSamples() const {
    // Approximate what has reached the speaker, not the end of the DMA queue.
    constexpr unsigned buffered = buffers * framesPerBuffer;
    return queued_ > buffered ? queued_ - buffered : 0;
}

bool SpeakerModule::finish(bool ok) {
    progress_ = nullptr;
    // The last i2s_write only queued the data. Advance a whole DMA ring before
    // uninstalling the driver, or the end of the voice message gets cut off.
    const int16_t silence[framesPerBuffer]{};
    for (int i = 0; ok && i <= buffers; ++i) ok = write(silence, framesPerBuffer);
    return i2s_driver_uninstall(port_) == ESP_OK && ok;
}

bool SpeakerModule::play(const voice::Message &message, bool (*progress)()) {
    if (!start()) return false;
    queued_ = 0;
    progress_ = progress;
    return finish(voice::decode(message, [](const int16_t *pcm, size_t n, void *self) {
        return static_cast<SpeakerModule *>(self)->write(pcm, n);
    }, this));
}
