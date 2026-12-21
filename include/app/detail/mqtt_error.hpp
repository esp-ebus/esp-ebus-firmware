// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdio>

// Pure MQTT error formatting helpers, exposed for host testing.
// Numeric values match esp_mqtt_error_type_t / esp_mqtt_connect_return_code_t
// from espressif/mqtt (checked via static_assert in src/app/mqtt.cpp).
namespace app::detail::mqtt {

inline const char* connectRefuseReason(int code) {
  switch (code) {
    case 1:
      return "unacceptable protocol version";
    case 2:
      return "client id rejected";
    case 3:
      return "server unavailable";
    case 4:
      return "bad username or password";
    case 5:
      return "not authorized (check username/password)";
    default:
      return "unknown";
  }
}

inline void formatError(char* buf, size_t buf_size, int error_type,
                        int connect_return_code, unsigned int tls_esp_err,
                        int sock_errno, const char* topic = nullptr) {
  if (buf == nullptr || buf_size == 0) return;
  switch (error_type) {
    case 1:  // MQTT_ERROR_TYPE_TCP_TRANSPORT
      std::snprintf(buf, buf_size,
                    "[MQTT] Transport error (esp_err=0x%x, sock_errno=%d)",
                    tls_esp_err, sock_errno);
      break;
    case 2:  // MQTT_ERROR_TYPE_CONNECTION_REFUSED
      std::snprintf(buf, buf_size, "[MQTT] Connection refused (code %d: %s)",
                    connect_return_code,
                    connectRefuseReason(connect_return_code));
      break;
    case 3:  // MQTT_ERROR_TYPE_SUBSCRIBE_FAILED
      if (topic != nullptr && topic[0] != '\0') {
        std::snprintf(buf, buf_size, "[MQTT] %s subscribe failed", topic);
      } else {
        std::snprintf(buf, buf_size, "[MQTT] Subscribe failed");
      }
      break;
    default:
      std::snprintf(buf, buf_size, "[MQTT] Error occurred (type %d)",
                    error_type);
      break;
  }
}

}  // namespace app::detail::mqtt
