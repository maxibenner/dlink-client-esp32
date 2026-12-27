#pragma once
#include <driver/i2s.h>
#include "VoiceMessage.h"

class AudioRecorderModule {
public:
    enum class Result { Recording, Complete, Failed };
    AudioRecorderModule(i2s_port_t port, int clock, int ws, int data)
        : port_(port), clock_(clock), ws_(ws), data_(data) {}
    bool start(voice::Message &message);
    Result pump(bool stopRequested);
    void cancel();
    unsigned seconds() const { return encoder_.samples() / voice::sampleRate; }

private:
    void releaseMic();
    const i2s_port_t port_;
    const int clock_, ws_, data_;
    QueueHandle_t events_ = nullptr;
    uint32_t started_ = 0;
    voice::Encoder encoder_;
};
