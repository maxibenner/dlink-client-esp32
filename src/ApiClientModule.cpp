#include "ApiClientModule.h"
#include "DeviceConfig.h"
#include "WifiModule.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>

namespace {
constexpr uint32_t deadlineMs = 20000;
constexpr size_t transferBuffer = 4096;
constexpr char selfInbox[] = "/v1/" KEY_CLIENT "/inbox";
constexpr char partnerInbox[] = "/v1/" KEY_RECIPIENT "/inbox";
constexpr char selfMessage[] = "/v1/" KEY_CLIENT "/inbox/message";
constexpr char partnerMessage[] = "/v1/" KEY_RECIPIENT "/inbox/message";
}

bool ApiClientModule::ready() {
    if (!pending_) return true;
    if (xSemaphoreTake(done_, 0) != pdTRUE) return false;
    pending_ = false;
    releaseClient(); // completed background deletion or cancelled request
    return true;
}

void ApiClientModule::close() {
    if (ready()) releaseClient();
}

void ApiClientModule::releaseClient() {
    if (client_) esp_http_client_cleanup(client_);
    client_ = nullptr;
}

bool ApiClientModule::start(Action action, voice::Message *message) {
    if (!ready()) return false;
    if (!done_) done_ = xSemaphoreCreateBinary();
    if (!done_) return false;
    action_ = action;
    message_ = message;
    pending_ = true;
    if (xTaskCreate(worker, "inbox", 12288, this, 1, nullptr) == pdPASS) return true;
    pending_ = false;
    return false;
}

bool ApiClientModule::deletePlayed() {
    return start(Action::Delete, nullptr);
}

ApiClientModule::Result ApiClientModule::run(Action action, voice::Message &message,
                                              bool (*progress)()) {
    if (!start(action, &message)) return Result::Error;
    const uint32_t start = millis();
    while (xSemaphoreTake(done_, pdMS_TO_TICKS(40)) != pdTRUE) {
        const bool expired = millis() - start >= deadlineMs;
        if (expired || !progress()) {
            // Interrupt socket I/O, but never delete a live task, its client or
            // its buffer. The UI can keep running even during DNS/TLS cleanup.
            WiFi.disconnect();
            Serial.println(expired ? "[HTTP] deadline" : "[HTTP] cancelled");
            return expired ? Result::Timeout : Result::Cancelled;
        }
    }
    pending_ = false;
    return result_;
}

void ApiClientModule::worker(void *arg) {
    auto *self = static_cast<ApiClientModule *>(arg);
    // On low-memory boards Wi-Fi was turned off before playback. All network
    // operations are serialized on this worker, including a silent reconnect.
    if (self->action_ == Action::Delete) {
        const auto connection = WifiModule::connect([] { return true; });
        self->result_ = connection == WifiModule::Connection::Connected ? self->request() : Result::Error;
        if (self->result_ != Result::Ok) Serial.println("[HTTP] delete not confirmed");
    } else {
        self->result_ = self->request();
    }
    if (self->action_ == Action::Delete || self->result_ == Result::Error || self->result_ == Result::Invalid)
        self->releaseClient();
    xSemaphoreGive(self->done_); // last access to all shared state
    vTaskDelete(nullptr);
}

// ESP-IDF delivers decoded HTTP body chunks, including chunked responses. No
// Stream::readBytes byte loop or filesystem I/O on the network path.
esp_err_t ApiClientModule::event(esp_http_client_event_t *evt) {
    auto &job = *static_cast<ApiClientModule *>(evt->user_data);
    if (evt->event_id == HTTP_EVENT_ON_HEADER && !strcasecmp(evt->header_key, "Content-Type")) {
        const char *v = evt->header_value;
        job.audioType_ = !strncasecmp(v, "audio/ogg", 9) && (!v[9] || v[9] == ';');
    }
    if (evt->event_id != HTTP_EVENT_ON_DATA || job.overflow_ || evt->data_len <= 0) return ESP_OK;
    const bool audio = job.action_ == Action::Download;
    const size_t limit = audio ? voice::capacity : sizeof(job.json_) - 1;
    const size_t count = evt->data_len;
    if (count > limit - job.received_) {
        job.overflow_ = true;
        return ESP_FAIL;
    }
    uint8_t *dest = audio ? job.message_->data : reinterpret_cast<uint8_t *>(job.json_);
    memcpy(dest + job.received_, evt->data, count);
    job.received_ += count;
    return ESP_OK;
}

ApiClientModule::Result ApiClientModule::request() {
    esp_http_client_method_t method = HTTP_METHOD_GET;
    const char *path = selfInbox;
    switch (action_) {
    case Action::SelfStatus: break;
    case Action::PartnerStatus: path = partnerInbox; break;
    case Action::Download:
        path = selfMessage;
        message_->size = 0;
        message_->samples = 0;
        if (!message_->data) return Result::Error;
        break;
    case Action::Upload:
        method = HTTP_METHOD_POST;
        path = partnerMessage;
        if (!voice::valid(*message_)) return Result::Invalid;
        break;
    case Action::Delete: method = HTTP_METHOD_DELETE; path = selfMessage; break;
    }
    // Accept either spelling of the base URL without sending //v1/... .
    String url(API_HOST);
    if (!url.length()) return Result::Error;
    if (url.endsWith("/")) url.remove(url.length() - 1);
    if (!url.concat(path)) return Result::Error;
    if (!client_) {
        esp_http_client_config_t config{};
        config.url = url.c_str();
        config.timeout_ms = 5000;
        config.disable_auto_redirect = true;
        config.buffer_size = transferBuffer;
        config.buffer_size_tx = transferBuffer;
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.event_handler = event;
        config.user_data = this;
        client_ = esp_http_client_init(&config);
        if (!client_) return Result::Error;
    } else if (esp_http_client_set_url(client_, url.c_str()) != ESP_OK) return Result::Error;
    if (esp_http_client_set_method(client_, method) != ESP_OK) return Result::Error;
    if (action_ == Action::Upload) {
        if (esp_http_client_set_header(client_, "Content-Type", "audio/ogg") != ESP_OK ||
            esp_http_client_set_post_field(client_, reinterpret_cast<const char *>(message_->data),
                                           message_->size) != ESP_OK) return Result::Error;
    } else {
        // IDF 4.4 clears the payload AND deletes Content-Type. GET and DELETE
        // normally have no such header, so NOT_FOUND is also success here.
        const esp_err_t cleared = esp_http_client_set_post_field(client_, nullptr, 0);
        if (cleared != ESP_OK && cleared != ESP_ERR_NOT_FOUND) return Result::Error;
    }

    received_ = 0;
    overflow_ = audioType_ = false;
    const uint32_t start = millis();
    const esp_err_t err = esp_http_client_perform(client_);
    const int code = esp_http_client_get_status_code(client_);
    const uint32_t elapsed = millis() - start;
    const size_t bytes = action_ == Action::Upload ? message_->size : received_;
    Serial.printf("[HTTP] action=%d status=%d err=%s %u bytes in %lu ms (%u B/s), free=%u\n",
                  int(action_), code, esp_err_to_name(err), unsigned(bytes), elapsed,
                  unsigned(bytes * 1000 / (elapsed ? elapsed : 1)), ESP.getFreeHeap());
    if (overflow_ || code == 422) return Result::Invalid;
    if (action_ == Action::Download && code == 404) return Result::Empty;
    if (err != ESP_OK || code != 200 || !esp_http_client_is_complete_data_received(client_))
        return Result::Error;
    if (action_ == Action::Download) {
        message_->size = received_;
        if (!audioType_ || !voice::valid(*message_, &message_->samples)) {
            message_->size = 0;
            return Result::Invalid;
        }
        return Result::Ok;
    }
    json_[received_] = 0;
    if (action_ == Action::Upload) {
        JsonDocument ack;
        if (deserializeJson(ack, json_, received_) || ack["to"] != KEY_RECIPIENT ||
            ack["bytes"].as<size_t>() != message_->size) return Result::Error;
        return Result::Ok;
    }
    if (!((received_ == 4 && !memcmp(json_, "true", 4)) ||
          (received_ == 5 && !memcmp(json_, "false", 5)))) return Result::Error;
    // A repeat DELETE after a lost response may find an already empty inbox.
    if (action_ == Action::Delete) return Result::Ok;
    return json_[0] == 't' ? Result::Full : Result::Empty;
}
