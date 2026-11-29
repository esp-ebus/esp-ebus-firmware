// SPDX-License-Identifier: GPL-3.0-or-later
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <ebus/detail/json_writer.hpp>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include "api/http_stub_state.hpp"
#include "api/telegram_api.hpp"
#include "app/ebus_test_helpers.hpp"
#include "app/telegram.hpp"
#include "network/http_utils.hpp"

class TelegramApiTestAccess {
 public:
  static uint32_t pendingSessionId() {
    TelegramApi* instance = TelegramApi::instance_;
    if (instance == nullptr) return 0;

    std::lock_guard<std::mutex> lock(instance->mutex_);
    for (const auto& pending : instance->pending_) {
      if (pending.occupied) return pending.session_id;
    }
    return 0;
  }
};

TEST_CASE("Telegram hex parsing validates raw frames", "[telegram_api]") {
  std::array<uint8_t, Telegram::max_telegram_bytes> payload{};
  size_t payload_size = 0;
  std::string_view error;

  REQUIRE(Telegram::parseHex("50 07 04 02 01 02", payload.data(),
                             payload.size(), payload_size, error));
  REQUIRE(payload_size == 6);
  REQUIRE(payload[0] == 0x50);
  REQUIRE(payload[1] == 0x07);
  REQUIRE(payload[2] == 0x04);
  REQUIRE(payload[3] == 0x02);
  REQUIRE(payload[4] == 0x01);
  REQUIRE(payload[5] == 0x02);

  const std::array<std::pair<std::string, std::string_view>, 7> invalid = {{
      {"not hex", "invalid_hex"},
      {"50 07", "telegram_too_short"},
      {"AA 07 04 00", "invalid_target"},
      {"50 07 04 11", "data_too_long"},
      {"50 07 04 02 01", "length_mismatch"},
      {"50 AA 04 00", "invalid_command_byte"},
      {std::string(Telegram::max_hex_line_bytes + 1, ' '), "line_too_long"},
  }};
  for (const auto& test_case : invalid) {
    INFO(test_case.first);
    REQUIRE_FALSE(Telegram::parseHex(test_case.first, payload.data(),
                                     payload.size(), payload_size, error));
    REQUIRE(error == test_case.second);
  }
}

TEST_CASE("Telegram failure response uses the settled envelope",
          "[telegram_api]") {
  std::string response;
  ebus::detail::JsonWriter writer(
      [&response](std::string_view chunk) { response.append(chunk); });
  Telegram::writeFailure(writer, "queue_full");

  REQUIRE(response == R"({"status":"failed","error":"queue_full"})");
}

TEST_CASE("Telegram transaction response uses the settled fields",
          "[telegram_api]") {
  const uint8_t master[] = {0x15, 0x07, 0x04, 0x02, 0x01, 0x02};
  const uint8_t slave[] = {0x02, 0x01, 0x02};
  ebus::ProtocolInfo info{};
  info.session_id = 123;
  info.telegram_type = ebus::TelegramType::master_slave;
  info.attempts = 1;
  info.master_view = ebus::ByteView(master, sizeof(master));
  info.slave_view = ebus::ByteView(slave, sizeof(slave));
  info.timestamp = 123456789;

  std::string response;
  ebus::detail::JsonWriter writer(
      [&response](std::string_view chunk) { response.append(chunk); });
  Telegram::writeTransaction(writer, info);

  REQUIRE(response.find(R"("session_id":123)") != std::string::npos);
  REQUIRE(response.find(R"("status":"ACK")") != std::string::npos);
  REQUIRE(response.find(R"("telegram_type":"master_slave")") !=
          std::string::npos);
  REQUIRE(response.find(R"("master_hex":"150704020102")") != std::string::npos);
  REQUIRE(response.find(R"("slave_hex":"020102")") != std::string::npos);
  REQUIRE(response.find(R"("protocol_error":null)") != std::string::npos);
  REQUIRE(response.find(R"("result":null)") != std::string::npos);
  REQUIRE(response.find(R"("timestamp":123456789)") != std::string::npos);
}

TEST_CASE("Telegram HTTP handler reports invalid frames as bad requests",
          "[telegram_api]") {
  HostHttpStub::clearRoutes();
  REQUIRE(TelegramApi::registerHandlers(reinterpret_cast<httpd_handle_t>(1)));
  REQUIRE(HostHttpStub::routes().size() == 1);
  REQUIRE(HostHttpStub::routes().front().uri == "/api/v1/app/telegram/send");
  httpd_req_t request{};
  request.body = R"({"hex":"invalid"})";
  request.content_len = static_cast<int>(request.body.size());

  REQUIRE(HostHttpStub::routes().front().handler(&request) == ESP_OK);
  REQUIRE(request.status == "400 Bad Request");
  REQUIRE(request.final_body == R"({"status":"failed","error":"invalid_hex"})");
}

TEST_CASE("Telegram HTTP response matches its protocol completion",
          "[telegram_api]") {
  REQUIRE(configureHostEbusController());
  HostHttpStub::clearRoutes();
  REQUIRE(TelegramApi::registerHandlers(reinterpret_cast<httpd_handle_t>(1)));
  QueueGuard queue;

  httpd_req_t request{};
  request.body = R"({"hex":"50 07 04 00"})";
  request.content_len = static_cast<int>(request.body.size());
  const auto handler = HostHttpStub::routes().front().handler;
  std::thread request_thread([&]() { handler(&request); });

  uint32_t session_id = 0;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(1);
  while (std::chrono::steady_clock::now() < deadline && session_id == 0) {
    session_id = TelegramApiTestAccess::pendingSessionId();
    if (session_id == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }

  if (session_id != 0) {
    queue.track(session_id);
    const uint8_t master[] = {0x15, 0x07, 0x04, 0x00};
    ebus::ProtocolInfo info{};
    info.session_id = session_id;
    info.telegram_type = ebus::TelegramType::master_slave;
    info.attempts = 1;
    info.master_view = ebus::ByteView(master, sizeof(master));
    info.timestamp = 123456789;
    TelegramApi::onProtocolInfo(info);
  }

  request_thread.join();
  REQUIRE(session_id != 0);
  REQUIRE(request.status == "200 OK");
  REQUIRE(request.final_body.find(R"("session_id":)") != std::string::npos);
  REQUIRE(request.final_body.find(R"("status":"ACK")") != std::string::npos);
  REQUIRE(request.final_body.find(R"("master_hex":"15070400")") !=
          std::string::npos);
}
