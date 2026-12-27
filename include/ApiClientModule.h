#pragma once
#include <Arduino.h>
#include <esp_http_client.h>
#include <freertos/semphr.h>
#include "VoiceMessage.h"

class ApiClientModule {
public:
    enum class Action { SelfStatus, PartnerStatus, Download, Upload, Delete };
    enum class Result { Ok, Full, Empty, Error, Invalid, Timeout, Cancelled };

    // The message and this instance have device lifetime. On timeout, the
    // worker retains exclusive ownership until ready() observes completion.
    Result run(Action action, voice::Message &message, bool (*progress)());
    // Only after complete playback. Does not borrow or touch the audio buffer.
    bool deletePlayed();
    bool ready();
    void close();

private:
    bool start(Action action, voice::Message *message);
    static void worker(void *arg);
    static esp_err_t event(esp_http_client_event_t *event);
    Result request();
    void releaseClient();
    SemaphoreHandle_t done_ = nullptr;
    bool pending_ = false; // only the UI task touches pending_
    esp_http_client_handle_t client_ = nullptr;
    Action action_{};
    Result result_{};
    voice::Message *message_ = nullptr;
    char json_[512];
    size_t received_ = 0;
    bool overflow_ = false;
    bool audioType_ = false;
};
