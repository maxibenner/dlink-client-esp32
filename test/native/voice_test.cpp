// Build on a host with libopus; see README.md. Optional paths export a 30s
// Ogg file, then verify a 30s file encoded by the browser.
#include "VoiceMessage.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace voice;

static bool countSamples(const int16_t *, size_t n, void *count) {
    assert(n && n <= frameSamples);
    *static_cast<unsigned *>(count) += n;
    return true;
}

static void check(const Message &m, unsigned length) {
    unsigned n = 0;
    unsigned duration = 0;
    assert(valid(m, &duration) && duration == length);
    assert(decode(m, countSamples, &n));
    assert(n == length);
}

int main(int argc, char **argv) {
    Encoder encoder;
    std::vector<uint8_t> storage(capacity + 1, 0x5a);
    Message m;
    m.data = storage.data();
    std::vector<int16_t> pcm(maxSamples);
    for (unsigned i = 0; i < maxSamples; ++i) pcm[i] = 9000 * sin(i * 0.173);
    assert(encoder.begin(m, 1234) && !encoder.finish() && !m.size);
    for (unsigned length : {1u, 216u, 217u, 320u, 321u, 15896u, 15897u, 16000u, maxSamples}) {
        assert(encoder.begin(m, 1234));
        for (unsigned i = 0; i < length; i += 249)
            assert(encoder.push(&pcm[i], std::min(249u, length - i)));
        assert(!encoder.push(pcm.data(), maxSamples - length + 1));
        assert(!m.size && encoder.finish());
        assert(m.samples == length);
        assert(storage[capacity] == 0x5a);
        check(m, length);
        const size_t size = m.size;
        for (size_t truncated : {size_t(0), size_t(26), size_t(45), size - 1, size + 1, capacity + 1}) {
            m.size = truncated;
            unsigned samples = length;
            assert(!valid(m, &samples) && samples == 0);
        }
        m.size = size;
        m.data[size - 1] ^= 0x80;
        assert(!valid(m));
        m.data[size - 1] ^= 0x80;
    }
    assert(m.size == 47464);
    printf("%s: %u samples → %zu bytes; length, bounds and CRC tests passed\n",
           opus_get_version_string(), maxSamples, m.size);
    if (argc > 1) {
        auto *f = fopen(argv[1], "wb");
        assert(f && fwrite(m.data, 1, m.size, f) == m.size);
        fclose(f);
    }
    if (argc > 2) {
        auto *f = fopen(argv[2], "rb");
        assert(f);
        m.size = fread(m.data, 1, capacity, f);
        fclose(f);
        check(m, maxSamples);
        puts("External file decoded correctly");
    }
}
