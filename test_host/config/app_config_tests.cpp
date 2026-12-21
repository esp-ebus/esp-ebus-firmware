// SPDX-License-Identifier: GPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "config/app_config.hpp"

TEST_CASE("AppConfig reset provides migration-safe defaults", "[app_config]") {
  AppConfig cfg;
  cfg.reset();

  // Values relied upon by the main.cpp migration (must match old fallbacks)
  REQUIRE(cfg.pwm.value == 130);
  REQUIRE(cfg.bus.window_us == 4350);
  REQUIRE(std::string(cfg.bus.address.c_str()) == "ff");
  REQUIRE(cfg.bus.system_inquiry == false);
  REQUIRE(cfg.bus.system_response == true);
  REQUIRE(cfg.bus.scan_on_startup == false);
  REQUIRE(std::string(cfg.sntp.server.c_str()) == "pool.ntp.org");
  REQUIRE(std::string(cfg.sntp.timezone.c_str()) == "UTC0");
  REQUIRE(std::string(cfg.mqtt_ha.thing_name.c_str()) == "esp-eBus");

  // reset() ships test WiFi credentials, so the default snapshot validates
  REQUIRE(cfg.isValid() == true);
}

TEST_CASE("AppConfig isValid accepts a fully populated config",
          "[app_config]") {
  AppConfig cfg;
  cfg.reset();
  cfg.network.wifi_ssid.assign("my-ssid");

  REQUIRE(cfg.isValid() == true);
}

TEST_CASE("AppConfig isValid rejects out-of-range values", "[app_config]") {
  AppConfig cfg;
  cfg.reset();
  cfg.network.wifi_ssid.assign("my-ssid");

  AppConfig bad = cfg;
  bad.pwm.value = 0;
  REQUIRE(bad.isValid() == false);

  bad = cfg;
  bad.bus.window_us = 4300;  // Below tZmin + guard
  REQUIRE(bad.isValid() == false);

  bad = cfg;
  bad.bus.window_us = 4425;  // Above tZmax - guard
  REQUIRE(bad.isValid() == false);

  bad = cfg;
  bad.bus.address.assign("");
  REQUIRE(bad.isValid() == false);

  bad = cfg;
  bad.network.wifi_ssid.assign("");
  REQUIRE(bad.isValid() == false);
}

TEST_CASE("AppConfig mergeFlatJson applies NVS-keyed string values",
          "[app_config]") {
  AppConfig cfg;
  cfg.reset();

  REQUIRE(
      cfg.mergeFlatJson(
          R"({"wifiSsid":"my-ssid","pwmValue":"200","busWindow":"4350",)"
          R"("sntpEnabled":"true","mqttEnabled":"1","scanOnStartup":"on"})") ==
      true);
  REQUIRE(std::string(cfg.network.wifi_ssid.c_str()) == "my-ssid");
  REQUIRE(cfg.pwm.value == 200);
  REQUIRE(cfg.bus.window_us == 4350);
  REQUIRE(cfg.sntp.enabled == true);
  REQUIRE(cfg.mqtt.enabled == true);
  REQUIRE(cfg.bus.scan_on_startup == true);
  // Untouched keys keep their values
  REQUIRE(std::string(cfg.bus.address.c_str()) == "ff");

  // Boolean false spellings
  REQUIRE(cfg.mergeFlatJson(R"({"sntpEnabled":"false"})") == true);
  REQUIRE(cfg.sntp.enabled == false);

  // Non-string values are rejected, like the legacy write path
  REQUIRE(cfg.mergeFlatJson(R"({"pwmValue":200})") == false);

  // Non-object JSON is rejected
  REQUIRE(cfg.mergeFlatJson(R"(not json)") == false);
}

TEST_CASE("AppConfig mergeFlatJson ignores unparseable ints", "[app_config]") {
  AppConfig cfg;
  cfg.reset();

  REQUIRE(cfg.mergeFlatJson(R"({"pwmValue":"abc","busWindow":"999999"})") ==
          true);
  REQUIRE(cfg.pwm.value == 130);
  REQUIRE(cfg.bus.window_us == 4350);
}

TEST_CASE("AppConfig mergeFlatJson collects unknown keys", "[app_config]") {
  AppConfig cfg;
  cfg.reset();

  std::vector<std::pair<std::string, std::string>> unknowns;
  REQUIRE(cfg.mergeFlatJson(R"({"customKey":"customValue","pwmValue":"100"})",
                            &unknowns) == true);
  REQUIRE(cfg.pwm.value == 100);
  REQUIRE(unknowns.size() == 1);
  REQUIRE(unknowns[0].first == "customKey");
  REQUIRE(unknowns[0].second == "customValue");

  REQUIRE(AppConfig::isKnownFlatKey("wifiSsid") == true);
  REQUIRE(AppConfig::isKnownFlatKey("customKey") == false);
}

TEST_CASE("AppConfig::collectDrift reports staged keys only", "[app_config]") {
  AppConfig live;
  live.reset();
  AppConfig requested = live;

  std::vector<std::string> keys;
  AppConfig::collectDrift(live, requested, keys);
  REQUIRE(keys.empty());

  requested.bus.address.assign("30");
  requested.mqtt.enabled = true;
  AppConfig::collectDrift(live, requested, keys);
  REQUIRE(keys.size() == 2);
  REQUIRE(keys[0] == "ebusAddress");
  REQUIRE(keys[1] == "mqttEnabled");
}

TEST_CASE("AppConfig mqttPayload selects the MQTT payload mode",
          "[app_config]") {
  AppConfig cfg;
  cfg.reset();
  REQUIRE(cfg.mqtt.payload_mode == MqttPayloadMode::json_multivalue);

  REQUIRE(cfg.mergeFlatJson(R"({"mqttPayload":"plain"})") == true);
  REQUIRE(cfg.mqtt.payload_mode == MqttPayloadMode::plain);
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPayload":"json_single"})") == true);
  REQUIRE(cfg.mqtt.payload_mode == MqttPayloadMode::json_singlevalue);
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPayload":"bogus"})") == true);
  REQUIRE(cfg.mqtt.payload_mode == MqttPayloadMode::json_multivalue);
  REQUIRE(AppConfig::isKnownFlatKey("mqttPayload") == true);
}

TEST_CASE("AppConfig mqttPass accepts up to max_pass_len and rejects longer",
          "[app_config]") {
  AppConfig cfg;
  cfg.reset();

  const std::string pass32(32, 'a');
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":")" + pass32 + R"("})") == true);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == pass32);

  const std::string pass64(AppConfig::Mqtt::max_pass_len, 'b');
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":")" + pass64 + R"("})") == true);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == pass64);

  // Empty password keeps the stored value.
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":""})") == true);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == pass64);

  // Exceeding max_pass_len fails with an error and leaves the value unchanged.
  const std::string pass65(AppConfig::Mqtt::max_pass_len + 1, 'c');
  std::string error;
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":")" + pass65 + R"("})", nullptr,
                            &error) == false);
  REQUIRE(error.find("bytes") != std::string::npos);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == pass64);

  // Escaped JSON sequences are decoded before checking length and storing.
  const std::string escaped64_bs = std::string(63, 'd') + R"(\\)";
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":")" + escaped64_bs + R"("})") ==
          true);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == std::string(63, 'd') + "\\");

  const std::string escaped64_quote = std::string(63, 'e') + R"(\")";
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":")" + escaped64_quote + R"("})") ==
          true);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == std::string(63, 'e') + "\"");

  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":"\u0041\u0042"})") == true);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == "AB");

  // Multi-byte UTF-8: 32 'é' = 64 bytes (accepted), 33 'é' = 66 bytes (rejected).
  std::string utf8_64;
  for (int i = 0; i < 32; ++i) utf8_64 += "\xC3\xA9";
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":")" + utf8_64 + R"("})") == true);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == utf8_64);

  std::string utf8_66 = utf8_64 + "\xC3\xA9";
  error.clear();
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":")" + utf8_66 + R"("})", nullptr,
                            &error) == false);
  REQUIRE(error.find("bytes") != std::string::npos);
  REQUIRE(std::string(cfg.mqtt.pass.c_str()) == utf8_64);

  // Invalid or NUL escape sequences are rejected.
  error.clear();
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":"bad\xescape"})", nullptr, &error) ==
          false);
  REQUIRE_FALSE(error.empty());
  error.clear();
  REQUIRE(cfg.mergeFlatJson(R"({"mqttPass":"bad\u0000nul"})", nullptr,
                            &error) == false);
  REQUIRE_FALSE(error.empty());
}
