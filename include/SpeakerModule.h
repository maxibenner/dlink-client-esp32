#pragma once
#include <driver/i2s.h>
#include "VoiceMessage.h"

class SpeakerModule {
public:
    SpeakerModule(i2s_port_t port, int clock, int ws, int data)
        : port_(port), clock_(clock), ws_(ws), data_(data) {}
    bool play(const voice::Message &message, bool (*progress)());
    unsigned playedSamples() const;

private:
    bool start();
    bool finish(bool ok);
    bool write(const int16_t *mono, size_t count);
    const i2s_port_t port_;
    const int clock_, ws_, data_;
    unsigned queued_ = 0;
    bool (*progress_)() = nullptr;
};
