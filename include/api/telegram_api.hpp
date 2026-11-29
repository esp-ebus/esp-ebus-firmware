// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#if defined(EBUS_INTERNAL)

#include <esp_http_server.h>

#include <array>
#include <condition_variable>
#include <cstdint>
#include <mutex>

#include "app/telegram.hpp"

class TelegramApi {
 public:
  static bool registerHandlers(httpd_handle_t server);
  static void onProtocolInfo(const ebus::ProtocolInfo& info);

 private:
  friend class TelegramApiTestAccess;

  static constexpr size_t max_pending_requests_ = 16;
  static constexpr uint32_t response_timeout_ms_ = 5000;

  struct PendingRequest {
    uint32_t session_id = 0;
    bool occupied = false;
    bool completed = false;
    Telegram::Completion completion{};
  };

  static TelegramApi* instance_;

  std::mutex mutex_;
  std::condition_variable completed_;
  std::array<PendingRequest, max_pending_requests_> pending_{};

  static esp_err_t handleSend(httpd_req_t* req);
  uint32_t submit(std::string_view hex, std::string_view& error);
  bool wait(uint32_t session_id, Telegram::Completion& completion);
};

#endif
