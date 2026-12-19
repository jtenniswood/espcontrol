// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <string>
#include <tuple>

#include "esphome/components/http_request/http_request.h"
#include "esphome/components/update/update_entity.h"
#include "esphome/core/component.h"

namespace esphome::c6_update {

class C6Update final : public update::UpdateEntity, public Component {
 public:
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  void check() override;
  void perform(bool force) override;
  bool checking() const { return this->checking_; }
  bool last_check_succeeded() const { return this->last_check_succeeded_; }

  void set_source_url(const char *url) { this->source_url_ = url; }
  void set_http_request_parent(http_request::HttpRequestComponent *parent) { this->http_request_parent_ = parent; }

 private:
  using Version = std::tuple<int, int, int>;
  struct CheckResult {
    Version latest{-1, -1, -1};
    std::string version;
    std::string url;
    std::array<uint8_t, 32> sha256{};
    const LogString *error{nullptr};
  };

  struct CheckJob {
    C6Update *updater;
    CheckResult result;
  };

  static void check_task_(void *argument);
  void fetch_manifest_(CheckResult &result);
  void finish_check_(CheckResult &result);
  bool stream_firmware_to_coprocessor_();

  http_request::HttpRequestComponent *http_request_parent_{nullptr};
  const char *source_url_{nullptr};
  Version current_{-1, -1, -1};
  std::string firmware_url_;
  std::array<uint8_t, 32> firmware_sha256_{};
  bool checking_{false};
  bool last_check_succeeded_{false};
  bool restarting_{false};
};

}  // namespace esphome::c6_update
