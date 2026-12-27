#pragma once

#include <stddef.h>
#include <stdint.h>
#include <opus.h>

// The device, Phoenix and the browser use the same bounded Ogg Opus profile.
namespace voice {
constexpr unsigned sampleRate = 16000;
constexpr unsigned maxSeconds = 30;
constexpr unsigned maxSamples = sampleRate * maxSeconds;
constexpr unsigned frameSamples = sampleRate / 50; // 20 ms
constexpr unsigned bitrate = 12000;
constexpr unsigned packetBytes = bitrate / 8 / 50;
constexpr unsigned perPage = 50;
constexpr size_t capacity = 49152;

struct Message {
    uint8_t *data = nullptr; // caller supplies capacity bytes
    size_t size = 0;
    unsigned samples = 0; // 16 kHz PCM samples, excluding Opus pre-skip and padding
};

// Single owner, one frame at a time. Only finish() publishes a usable message.
class Encoder {
public:
    Encoder() = default;
    Encoder(const Encoder &) = delete;
    Encoder &operator=(const Encoder &) = delete;
    ~Encoder() { cancel(); }
    bool begin(Message &output, uint32_t serial);
    bool push(const int16_t *samples, size_t count);
    bool finish();
    void cancel();
    unsigned samples() const { return samples_; }

private:
    bool packet(const int16_t *pcm);
    bool page(uint8_t flags, unsigned granule, const uint8_t *payload,
              unsigned count, unsigned bytes);
    OpusEncoder *codec_ = nullptr;
    Message *out_ = nullptr;
    size_t used_ = 0;
    uint32_t serial_ = 0, sequence_ = 0;
    unsigned samples_ = 0, packets_ = 0, pending_ = 0;
    uint8_t payload_[perPage * packetBytes];
    int16_t frame_[frameSamples];
};

bool valid(const Message &message, unsigned *samples = nullptr);
using Sink = bool (*)(const int16_t *samples, size_t count, void *context);
bool decode(const Message &message, Sink sink, void *context);
} // namespace voice
