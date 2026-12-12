#include "airplay_cover.h"

#if defined(USE_ESP32) && defined(USE_AIRPLAY_COVER)

#include "esphome/components/network/ip_address.h"
#include "esphome/components/network/util.h"
#include "esphome/core/log.h"

#include <cinttypes>
#include <cstring>

namespace esphome::airplay_ {

static const char *const TAG = "airplay.cover";

CoverData::~CoverData() {
  if (this->data != nullptr) {
    RAMAllocator<uint8_t> allocator;
    allocator.deallocate(this->data, this->size);
  }
}

void AirPlayCover::setup() {
  this->base_->init();
  this->base_->add_handler(this);
  this->changed_ = true;  // Publish the empty URL
}

void AirPlayCover::dump_config() {
  ESP_LOGCONFIG(TAG,
                "AirPlay Cover:\n"
                "  Path: %s\n"
                "  Max size: %u bytes",
                this->path_, static_cast<unsigned>(this->max_size_));
  if (this->url_sensor_ != nullptr)
    LOG_TEXT_SENSOR("  ", "URL", this->url_sensor_);
}

void AirPlayCover::loop() {
  if (!this->changed_.exchange(false))
    return;
  this->publish_url_();
}

void AirPlayCover::publish_url_() {
  bool have;
  bool png = false;
  uint32_t version;
  {
    LockGuard guard(this->lock_);
    have = this->current_ != nullptr;
    if (have)
      png = this->current_->png;
    version = this->version_;
  }
  std::string url;
  if (have) {
    char ip[network::IP_ADDRESS_BUFFER_SIZE] = {0};
    for (auto &address : network::get_ip_addresses()) {
      if (address.is_ip4()) {
        address.str_to(ip);
        break;
      }
    }
    if (ip[0] == '\0') {
      this->changed_ = true;  // No address yet, try again
      return;
    }
    char buf[96];
    snprintf(buf, sizeof(buf), "http://%s%s?v=%" PRIu32 "&type=%s", ip, this->path_, version, png ? "png" : "jpeg");
    url = buf;
  }
  ESP_LOGD(TAG, "Cover %s", have ? url.c_str() : "cleared");
  if (this->url_sensor_ != nullptr && url != this->last_url_)
    this->url_sensor_->publish_state(url);
  this->last_url_ = url;
}

bool AirPlayCover::canHandle(AsyncWebServerRequest *request) const {
  if (request->method() != HTTP_GET)
    return false;
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  return request->url_to(url_buf) == this->path_;
}

void AirPlayCover::handleRequest(AsyncWebServerRequest *request) {
  std::shared_ptr<CoverData> cover;
  {
    LockGuard guard(this->lock_);
    cover = this->current_;
  }
  if (cover == nullptr) {
    request->send(404, "text/plain", "No cover");
    return;
  }
  // The shared pointer keeps the data alive until the response has been sent
  auto *response = request->beginResponse(200, cover->png ? "image/png" : "image/jpeg", cover->data, cover->size);
  response->addHeader("Cache-Control", "no-cache");
  request->send(response);
}

bool AirPlayCover::cover_begin(bool png, size_t size) {
  this->incoming_.reset();
  this->received_ = 0;
  if (size == 0 || size > this->max_size_) {
    ESP_LOGW(TAG, "Cover of %u bytes skipped (max %u)", static_cast<unsigned>(size),
             static_cast<unsigned>(this->max_size_));
    return false;
  }
  RAMAllocator<uint8_t> allocator;  // PSRAM first
  uint8_t *data = allocator.allocate(size);
  if (data == nullptr) {
    ESP_LOGW(TAG, "No memory for a cover of %u bytes", static_cast<unsigned>(size));
    return false;
  }
  auto cover = std::make_shared<CoverData>();
  cover->data = data;
  cover->size = size;
  cover->png = png;
  this->incoming_ = std::move(cover);
  return true;
}

void AirPlayCover::cover_data(const uint8_t *data, size_t length) {
  if (this->incoming_ == nullptr)
    return;
  const size_t take = std::min(length, this->incoming_->size - this->received_);
  std::memcpy(this->incoming_->data + this->received_, data, take);
  this->received_ += take;
}

void AirPlayCover::cover_end(bool complete) {
  if (this->incoming_ == nullptr)
    return;
  if (complete && this->received_ == this->incoming_->size) {
    LockGuard guard(this->lock_);
    this->current_ = std::move(this->incoming_);
    this->version_++;
    this->changed_ = true;
  } else {
    ESP_LOGW(TAG, "Cover incomplete (%u of %u bytes)", static_cast<unsigned>(this->received_),
             static_cast<unsigned>(this->incoming_->size));
  }
  this->incoming_.reset();
}

void AirPlayCover::cover_clear() {
  this->incoming_.reset();
  LockGuard guard(this->lock_);
  if (this->current_ != nullptr) {
    this->current_.reset();
    this->version_++;
    this->changed_ = true;
  }
}

}  // namespace esphome::airplay_

#endif
