// SPDX-License-Identifier: GPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "app/detail/mqtt_error.hpp"

TEST_CASE("MQTT error formatting covers connection refused codes",
          "[mqtt_error]") {
  char buf[128]{};

  app::detail::mqtt::formatError(buf, sizeof(buf), 2, 5, 0, 0);
  REQUIRE(std::string(buf) ==
          "[MQTT] Connection refused (code 5: not authorized (check "
          "username/password))");

  app::detail::mqtt::formatError(buf, sizeof(buf), 2, 4, 0, 0);
  REQUIRE(std::string(buf) ==
          "[MQTT] Connection refused (code 4: bad username or password)");

  app::detail::mqtt::formatError(buf, sizeof(buf), 2, 99, 0, 0);
  REQUIRE(std::string(buf) == "[MQTT] Connection refused (code 99: unknown)");
}

TEST_CASE("MQTT error formatting covers transport, subscribe, and unknown",
          "[mqtt_error]") {
  char buf[128]{};

  app::detail::mqtt::formatError(buf, sizeof(buf), 1, 0, 0x8001, 111);
  REQUIRE(std::string(buf) ==
          "[MQTT] Transport error (esp_err=0x8001, sock_errno=111)");

  app::detail::mqtt::formatError(buf, sizeof(buf), 3, 0, 0, 0);
  REQUIRE(std::string(buf) == "[MQTT] Subscribe failed");

  app::detail::mqtt::formatError(buf, sizeof(buf), 3, 0, 0, 0, "ebus/123/set/#");
  REQUIRE(std::string(buf) == "[MQTT] ebus/123/set/# subscribe failed");

  app::detail::mqtt::formatError(buf, sizeof(buf), 0, 0, 0, 0);
  REQUIRE(std::string(buf) == "[MQTT] Error occurred (type 0)");
}

TEST_CASE("MQTT error formatting handles null or zero-sized buffers",
          "[mqtt_error]") {
  char buf[8] = "abcdefg";
  app::detail::mqtt::formatError(nullptr, 16, 2, 5, 0, 0);
  app::detail::mqtt::formatError(buf, 0, 2, 5, 0, 0);
  REQUIRE(std::string(buf) == "abcdefg");
}
