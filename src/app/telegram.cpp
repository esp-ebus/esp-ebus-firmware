// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(EBUS_INTERNAL)

#include "app/telegram.hpp"

#include <algorithm>

#include "app/ebus_accessor.hpp"
#include "ebus/address.hpp"
#include "ebus/detail/protocol_limits.hpp"
#include "ebus/types.hpp"

namespace Telegram {
namespace {

bool isHexDigit(char value) {
  return (value >= '0' && value <= '9') || (value >= 'a' && value <= 'f') ||
         (value >= 'A' && value <= 'F');
}

uint8_t hexValue(char value) {
  if (value >= '0' && value <= '9') return static_cast<uint8_t>(value - '0');
  if (value >= 'a' && value <= 'f')
    return static_cast<uint8_t>(value - 'a' + 10);
  return static_cast<uint8_t>(value - 'A' + 10);
}

std::string_view statusToString(const ebus::ProtocolInfo& info) {
  if (!info.is_error) return "ACK";
  switch (info.protocol_error) {
    case ebus::ProtocolError::fsm_timeout:
    case ebus::ProtocolError::total_transfer_timeout:
      return "timeout";
    case ebus::ProtocolError::arbitration_lost:
    case ebus::ProtocolError::error_active_master:
    case ebus::ProtocolError::error_active_master_ack:
      return "bus_error";
    case ebus::ProtocolError::error_active_slave:
    case ebus::ProtocolError::error_active_slave_ack:
      return "NAK";
    default:
      return "error";
  }
}

}  // namespace

bool parseHex(std::string_view hex, uint8_t* payload, size_t capacity,
              size_t& payload_size, std::string_view& error) {
  payload_size = 0;
  error = "invalid_hex";
  if (hex.size() > max_hex_line_bytes) {
    error = "line_too_long";
    return false;
  }
  if (payload == nullptr) return false;

  for (size_t i = 0; i < hex.size();) {
    while (i < hex.size() && (hex[i] == ' ' || hex[i] == '\t')) ++i;
    if (i == hex.size()) break;
    if (!isHexDigit(hex[i]) || i + 1 >= hex.size() || !isHexDigit(hex[i + 1])) {
      return false;
    }
    if (payload_size >= capacity) {
      error = "line_too_long";
      return false;
    }
    payload[payload_size++] =
        static_cast<uint8_t>((hexValue(hex[i]) << 4) | hexValue(hex[i + 1]));
    i += 2;
  }

  if (payload_size == 0) return false;
  if (payload_size < 4) {
    error = "telegram_too_short";
    return false;
  }
  if (payload[0] == ebus::Symbols::syn || payload[0] == ebus::Symbols::ext) {
    error = "invalid_target";
    return false;
  }
  if (payload[3] > ebus::detail::SequenceLimits::max_data_bytes) {
    error = "data_too_long";
    return false;
  }
  if (payload_size != static_cast<size_t>(4 + payload[3])) {
    error = "length_mismatch";
    return false;
  }
  if (payload[1] == ebus::Symbols::syn || payload[1] == ebus::Symbols::ext ||
      payload[2] == ebus::Symbols::syn || payload[2] == ebus::Symbols::ext) {
    error = "invalid_command_byte";
    return false;
  }

  error = {};
  return true;
}

uint32_t enqueueHex(std::string_view hex, std::string_view& error) {
  uint8_t payload[max_telegram_bytes]{};
  size_t payload_size = 0;
  if (!parseHex(hex, payload, sizeof(payload), payload_size, error)) return 0;

  const uint32_t session_id = getEbusController().enqueue(
      app::priority::send, ebus::ByteView(payload, payload_size));
  if (session_id == 0) error = "queue_full";
  return session_id;
}

void copyCompletion(Completion& completion, const ebus::ProtocolInfo& info) {
  completion.info = info;
  const size_t master_size =
      std::min(info.master_view.size(), completion.master.size());
  const size_t slave_size =
      std::min(info.slave_view.size(), completion.slave.size());
  if (master_size > 0) {
    std::copy_n(info.master_view.data(), master_size, completion.master.data());
  }
  if (slave_size > 0) {
    std::copy_n(info.slave_view.data(), slave_size, completion.slave.data());
  }
  completion.info.master_view =
      ebus::ByteView(completion.master.data(), master_size);
  completion.info.slave_view =
      ebus::ByteView(completion.slave.data(), slave_size);
}

void writeFailure(ebus::detail::JsonWriter& writer, std::string_view reason) {
  auto scope = writer.objectScope();
  writer.writeField("status", "failed");
  writer.writeField("error", reason);
}

void writeTransaction(ebus::detail::JsonWriter& writer,
                      const ebus::ProtocolInfo& info) {
  auto scope = writer.objectScope();
  writer.writeField("session_id", info.session_id);
  writer.writeField("status", statusToString(info));
  writer.writeField("telegram_type", ebus::toString(info.telegram_type));
  writer.writeField("attempts", static_cast<uint32_t>(info.attempts));
  if (info.master_view.size() > 0) {
    writer.writeFieldHex("master_hex", info.master_view);
  }
  if (info.telegram_type == ebus::TelegramType::master_slave &&
      info.slave_view.size() > 0) {
    writer.writeFieldHex("slave_hex", info.slave_view);
  }
  if (info.is_error) {
    writer.writeField("protocol_error", ebus::toString(info.protocol_error));
    writer.writeField("result", ebus::toString(info.result));
  } else {
    writer.writeField("protocol_error", nullptr);
    writer.writeField("result", nullptr);
  }
  writer.writeField("timestamp", info.timestamp);
}

}  // namespace Telegram
#endif
