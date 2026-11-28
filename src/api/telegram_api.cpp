// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(EBUS_INTERNAL)

#include "api/telegram_api.hpp"

#include <algorithm>
#include <chrono>
#include <ebus/detail/json_reader.hpp>
#include <ebus/detail/json_writer.hpp>
#include <string>

#include "app/telegram.hpp"
#include "network/http.hpp"
#include "network/http_utils.hpp"

namespace {

std::string makeFailure(std::string_view reason) {
  std::string body;
  ebus::detail::JsonWriter writer(
      [&body](std::string_view chunk) { body.append(chunk); });
  Telegram::writeFailure(writer, reason);
  return body;
}

bool getHexField(std::string_view body, std::string_view& hex) {
  ebus::detail::JsonReader reader(body);
  if (reader.next() != ebus::detail::JsonReader::Token::object_start) {
    return false;
  }
  bool found = false;
  reader.forEachField(
      [&](std::string_view key, ebus::detail::JsonReader& value) {
        if (key == "hex" &&
            value.next() == ebus::detail::JsonReader::Token::string) {
          hex = value.value();
          found = true;
        }
        return true;
      });
  return found;
}

}  // namespace

TelegramApi* TelegramApi::instance_ = nullptr;

bool TelegramApi::registerHandlers(httpd_handle_t server) {
  if (server == nullptr) return false;
  static TelegramApi api;
  instance_ = &api;
  return registerUri("/api/v1/app/telegram/send", HTTP_POST, handleSend);
}

esp_err_t TelegramApi::handleSend(httpd_req_t* req) {
  if (instance_ == nullptr) {
    HttpUtils::sendResponse(req, "503 Service Unavailable",
                            "application/json;charset=utf-8",
                            makeFailure("queue_full"));
    return ESP_OK;
  }

  std::array<char, Telegram::max_hex_line_bytes> hex_buffer{};
  size_t hex_size = 0;
  std::string_view error;
  {
    HttpUtils::StreamingReader body(req);
    if (!body.isValid() || !body.feedAll()) {
      error = "line_too_long";
    } else {
      body.endOfInput();
      std::string_view hex;
      if (!getHexField(body.jsonReader().remaining(), hex)) {
        error = "invalid_hex";
      } else if (hex.size() > hex_buffer.size()) {
        error = "line_too_long";
      } else {
        hex_size = hex.size();
        std::copy(hex.begin(), hex.end(), hex_buffer.begin());
      }
    }
  }
  if (!error.empty()) {
    HttpUtils::sendResponse(req, "400 Bad Request",
                            "application/json;charset=utf-8",
                            makeFailure(error));
    return ESP_OK;
  }

  const uint32_t session_id =
      instance_->submit(std::string_view(hex_buffer.data(), hex_size), error);
  if (session_id == 0) {
    const char* status =
        error == "queue_full" ? "503 Service Unavailable" : "400 Bad Request";
    HttpUtils::sendResponse(req, status, "application/json;charset=utf-8",
                            makeFailure(error));
    return ESP_OK;
  }

  Telegram::Completion completion;
  if (!instance_->wait(session_id, completion)) {
    HttpUtils::sendResponse(req, "504 Gateway Timeout",
                            "application/json;charset=utf-8",
                            makeFailure("transaction_timeout"));
    return ESP_OK;
  }

  std::string response;
  ebus::detail::JsonWriter writer(
      [&response](std::string_view chunk) { response.append(chunk); });
  Telegram::writeTransaction(writer, completion.info);
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          response);
  return ESP_OK;
}

void TelegramApi::onProtocolInfo(const ebus::ProtocolInfo& info) {
  if (instance_ == nullptr || info.session_id == 0) return;

  std::lock_guard<std::mutex> lock(instance_->mutex_);
  for (PendingRequest& request : instance_->pending_) {
    if (request.occupied && request.session_id == info.session_id) {
      Telegram::copyCompletion(request.completion, info);
      request.completed = true;
      instance_->completed_.notify_all();
      return;
    }
  }
}

uint32_t TelegramApi::submit(std::string_view hex, std::string_view& error) {
  std::lock_guard<std::mutex> lock(mutex_);
  PendingRequest* free_request = nullptr;
  for (PendingRequest& request : pending_) {
    if (!request.occupied) {
      free_request = &request;
      break;
    }
  }
  if (free_request == nullptr) {
    error = "queue_full";
    return 0;
  }

  const uint32_t session_id = Telegram::enqueueHex(hex, error);
  if (session_id == 0) return 0;

  *free_request = PendingRequest{};
  free_request->session_id = session_id;
  free_request->occupied = true;
  return session_id;
}

bool TelegramApi::wait(uint32_t session_id, Telegram::Completion& completion) {
  std::unique_lock<std::mutex> lock(mutex_);
  PendingRequest* request = nullptr;
  for (PendingRequest& candidate : pending_) {
    if (candidate.occupied && candidate.session_id == session_id) {
      request = &candidate;
      break;
    }
  }
  if (request == nullptr) return false;

  const bool completed =
      completed_.wait_for(lock, std::chrono::milliseconds(response_timeout_ms_),
                          [request]() { return request->completed; });
  if (completed) {
    completion = request->completion;
    completion.info.master_view = ebus::ByteView(
        completion.master.data(), request->completion.info.master_view.size());
    completion.info.slave_view = ebus::ByteView(
        completion.slave.data(), request->completion.info.slave_view.size());
  }
  *request = PendingRequest{};
  return completed;
}

#endif
