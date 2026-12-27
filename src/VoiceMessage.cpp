#include "VoiceMessage.h"
#include <string.h>

namespace voice {
namespace {
// Ogg granules use 48 kHz regardless of the Opus encoder's input rate.
constexpr unsigned scale = 48000 / sampleRate;
constexpr unsigned ticks = frameSamples * scale;
constexpr unsigned preSkip = 312; // VOIP lookahead in granule units
constexpr unsigned delaySamples = preSkip / scale;
constexpr uint8_t head[] = {'O','p','u','s','H','e','a','d', 1, 1,
    preSkip & 255, preSkip >> 8, sampleRate & 255, sampleRate >> 8, 0, 0, 0, 0, 0};
constexpr uint8_t tags[] = {'O','p','u','s','T','a','g','s', 5,0,0,0,
    'D','L','i','n','k', 0,0,0,0};
constexpr unsigned maxPackets = (maxSamples + delaySamples + frameSamples - 1) / frameSamples;
static_assert(sizeof(head) + sizeof(tags) + 56 + maxPackets * (1 + packetBytes) +
              27 * ((maxPackets + perPage - 1) / perPage) <= capacity, "voice buffer too small");

void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = v >> (i * 8);
}
uint32_t get32(const uint8_t *p) {
    uint32_t v = 0;
    for (unsigned i = 0; i < 4; ++i) v |= uint32_t(p[i]) << (i * 8);
    return v;
}
uint32_t checksum(const uint8_t *p, size_t n) {
    uint32_t crc = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i < 22 || i >= 26) crc ^= uint32_t(p[i]) << 24;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc << 1) ^ ((crc >> 31) ? 0x04c11db7u : 0u);
    }
    return crc;
}
} // namespace

bool Encoder::page(uint8_t flags, unsigned granule, const uint8_t *payload,
                   unsigned count, unsigned bytes) {
    const size_t size = 27 + count * (1 + bytes);
    if (!count || size > capacity - used_) return false;
    uint8_t *p = out_->data + used_;
    memcpy(p, "OggS\0", 5);
    p[5] = flags;
    put32(p + 6, granule);
    put32(p + 10, 0);
    put32(p + 14, serial_);
    put32(p + 18, sequence_++);
    p[26] = count;
    memset(p + 27, bytes, count);
    memcpy(p + 27 + count, payload, count * bytes);
    put32(p + 22, checksum(p, size));
    used_ += size;
    return true;
}

bool Encoder::begin(Message &output, uint32_t serial) {
    cancel();
    output.size = 0;
    output.samples = 0;
    if (!output.data) return false;
    out_ = &output;
    serial_ = serial;
    used_ = sequence_ = samples_ = packets_ = pending_ = 0;
    int err = OPUS_OK;
    int lookahead = 0;
    codec_ = opus_encoder_create(sampleRate, 1, OPUS_APPLICATION_VOIP, &err);
    if (!codec_ || err != OPUS_OK ||
        opus_encoder_ctl(codec_, OPUS_SET_BITRATE(bitrate)) != OPUS_OK ||
        opus_encoder_ctl(codec_, OPUS_SET_VBR(0)) != OPUS_OK ||
        opus_encoder_ctl(codec_, OPUS_SET_COMPLEXITY(1)) != OPUS_OK ||
        opus_encoder_ctl(codec_, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE)) != OPUS_OK ||
        opus_encoder_ctl(codec_, OPUS_SET_BANDWIDTH(OPUS_BANDWIDTH_WIDEBAND)) != OPUS_OK ||
        opus_encoder_ctl(codec_, OPUS_SET_LSB_DEPTH(16)) != OPUS_OK ||
        opus_encoder_ctl(codec_, OPUS_GET_LOOKAHEAD(&lookahead)) != OPUS_OK ||
        lookahead != int(delaySamples) ||
        !page(2, 0, head, 1, sizeof(head)) || !page(0, 0, tags, 1, sizeof(tags))) {
        cancel();
        return false;
    }
    return true;
}

bool Encoder::packet(const int16_t *pcm) {
    if (pending_ == perPage) {
        if (!page(0, packets_ * ticks, payload_, pending_, packetBytes)) return false;
        pending_ = 0;
    }
    const int bytes = opus_encode(codec_, pcm, frameSamples,
                                  payload_ + pending_ * packetBytes, packetBytes);
    if (bytes != int(packetBytes)) return false;
    ++pending_;
    ++packets_;
    return true;
}

bool Encoder::push(const int16_t *pcm, size_t count) {
    if (!codec_ || !pcm || count > maxSamples - samples_) return false;
    while (count) {
        const unsigned offset = samples_ % frameSamples;
        const unsigned n = count < frameSamples - offset ? count : frameSamples - offset;
        memcpy(frame_ + offset, pcm, n * sizeof(*pcm));
        samples_ += n;
        count -= n;
        pcm += n;
        if (offset + n == frameSamples && !packet(frame_)) {
            cancel();
            return false;
        }
    }
    return true;
}

bool Encoder::finish() {
    if (!codec_ || !samples_) {
        cancel();
        return false;
    }
    // Flush lookahead even at an exact frame boundary; trim padding via EOS.
    unsigned offset = samples_ % frameSamples;
    while (packets_ * frameSamples < samples_ + delaySamples) {
        memset(frame_ + offset, 0, (frameSamples - offset) * sizeof(*frame_));
        if (!packet(frame_)) {
            cancel();
            return false;
        }
        offset = 0;
    }
    const bool ok = page(4, preSkip + samples_ * scale, payload_, pending_, packetBytes);
    if (ok) {
        out_->size = used_;
        out_->samples = samples_;
    }
    cancel();
    return ok;
}

void Encoder::cancel() {
    if (codec_) opus_encoder_destroy(codec_);
    codec_ = nullptr;
    out_ = nullptr;
}

namespace {
// Parse only the DLink subset. Never trust a page length or granule from the network.
bool walk(const Message &msg, OpusDecoder *decoder, Sink sink, void *context,
          unsigned *samples = nullptr) {
    if (!msg.data || msg.size > capacity) return false;
    size_t pos = 0;
    unsigned packets = 0;
    uint32_t serial = 0;
    for (unsigned seq = 0; msg.size - pos >= 28; ++seq) {
        const uint8_t *p = msg.data + pos;
        const unsigned count = p[26];
        const unsigned granule = get32(p + 6);
        if (!seq) serial = get32(p + 14);
        if (memcmp(p, "OggS\0", 5) || get32(p + 10) || get32(p + 14) != serial ||
            get32(p + 18) != seq || !count || msg.size - pos < 27 + count) return false;
        size_t body = 0;
        for (unsigned i = 0; i < count; ++i) body += p[27 + i];
        const size_t pageSize = 27 + count + body;
        if (pageSize > msg.size - pos || get32(p + 22) != checksum(p, pageSize)) return false;
        const uint8_t *data = p + 27 + count;
        pos += pageSize;
        if (seq == 0) {
            if (p[5] != 2 || granule || count != 1 || body != sizeof(head) ||
                memcmp(data, head, sizeof(head))) return false;
            continue;
        }
        if (seq == 1) {
            if (p[5] || granule || body < 16 || memcmp(data, "OpusTags", 8) ||
                get32(data + 8) > body - 16 || p[26 + count] == 255) return false;
            for (unsigned i = 1; i < count; ++i) if (p[26 + i] != 255) return false;
            continue;
        }
        if ((p[5] != 0 && p[5] != 4) || count > perPage || packets + count > maxPackets ||
            body != count * packetBytes) return false;
        const unsigned end = (packets + count) * ticks;
        const bool last = p[5] == 4;
        if (last) {
            if (pos != msg.size || granule <= preSkip || granule > preSkip + maxSamples * scale ||
                granule % scale || granule <= end - ticks || granule > end) return false;
        } else if (granule != end) return false;
        for (unsigned i = 0; i < count; ++i, ++packets, data += packetBytes) {
            if (p[27 + i] != packetBytes || opus_packet_get_nb_channels(data) != 1 ||
                opus_packet_get_nb_samples(data, packetBytes, sampleRate) != int(frameSamples)) return false;
            if (decoder) {
                int16_t pcm[frameSamples];
                if (opus_decode(decoder, data, packetBytes, pcm, frameSamples, 0) != int(frameSamples)) return false;
                const unsigned skip = packets ? 0 : delaySamples;
                const unsigned n = last && i + 1 == count ? granule / scale - packets * frameSamples : frameSamples;
                if (!sink(pcm + skip, n - skip, context)) return false;
            }
        }
        if (last) {
            if (samples) *samples = (granule - preSkip) / scale;
            return true;
        }
    }
    return false;
}
} // namespace

bool valid(const Message &message, unsigned *samples) {
    if (samples) *samples = 0;
    return walk(message, nullptr, nullptr, nullptr, samples);
}

bool decode(const Message &message, Sink sink, void *context) {
    if (!sink || !valid(message)) return false;
    int error = OPUS_OK;
    OpusDecoder *decoder = opus_decoder_create(sampleRate, 1, &error);
    if (!decoder) return false;
    const bool ok = error == OPUS_OK && walk(message, decoder, sink, context);
    opus_decoder_destroy(decoder);
    return ok;
}
} // namespace voice
