#pragma once

#include "esphome/core/defines.h"

#if defined(USE_ESP32) && defined(USE_AIRPLAY_COVER)

#include "esphome/components/airplay/airplay_hub.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>

namespace esphome::airplay_ {

/// One received cover, kept in PSRAM. Shared, so that an HTTP response can still send it while a new one arrives.
struct CoverData {
  uint8_t *data{nullptr};
  size_t size{0};
  bool png{false};
  ~CoverData();
};

/// Keeps the cover art as the sender sent it and serves it at http://<device>/cover (JPEG or PNG).
class AirPlayCover : public Component, public AsyncWebHandler, public AirPlayCoverSink {
 public:
  explicit AirPlayCover(web_server_base::WebServerBase *base) : base_(base) {}

  void set_hub(AirPlayHub *hub) { this->hub_ = hub; }
  void set_max_size(size_t max_size) { this->max_size_ = max_size; }
  void set_path(const char *path) { this->path_ = path; }
  void set_url_sensor(text_sensor::TextSensor *sensor) { this->url_sensor_ = sensor; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  // After the network, like other web handlers
  float get_setup_priority() const override { return setup_priority::WIFI - 1.0f; }

  // AsyncWebHandler, web server task
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;

  // AirPlayCoverSink, AirPlay task
  bool cover_begin(bool png, size_t size) override;
  void cover_data(const uint8_t *data, size_t length) override;
  void cover_end(bool complete) override;
  void cover_clear() override;

 protected:
  void publish_url_();

  web_server_base::WebServerBase *base_;
  AirPlayHub *hub_{nullptr};
  text_sensor::TextSensor *url_sensor_{nullptr};
  size_t max_size_{1024 * 1024};
  const char *path_{"/cover"};

  // Written by the AirPlay task only
  std::shared_ptr<CoverData> incoming_;
  size_t received_{0};

  Mutex lock_;
  std::shared_ptr<CoverData> current_;  // Guarded by lock_
  uint32_t version_{0};                 // Guarded by lock_
  std::atomic<bool> changed_{false};
  std::string last_url_;
};

}  // namespace esphome::airplay_

#endif
