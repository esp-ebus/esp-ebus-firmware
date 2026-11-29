// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(EBUS_INTERNAL)

#include "app/telegram.hpp"

#include "app/ebus_accessor.hpp"
#include "ebus/detail/telegram_request.hpp"
#include "ebus/detail/telegram_transaction.hpp"
#include "ebus/priority.hpp"
#include "ebus/types.hpp"

namespace Telegram {

bool parseHex(std::string_view hex, uint8_t* payload, size_t capacity,
              size_t& payload_size, std::string_view& error) {
  const auto request_error = ebus::detail::parseTelegramRequestHex(
      hex, payload, capacity, payload_size);
  if (request_error != ebus::detail::TelegramRequestError::none) {
    error = ebus::detail::toString(request_error);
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
      ebus::priority::send, ebus::ByteView(payload, payload_size));
  if (session_id == 0) error = "queue_full";
  return session_id;
}

void copyCompletion(Completion& completion, const ebus::ProtocolInfo& info) {
  ebus::detail::copyTelegramTransaction(completion, info);
}

void writeFailure(ebus::detail::JsonWriter& writer, std::string_view reason) {
  ebus::detail::writeTelegramFailure(writer, reason);
}

void writeTransaction(ebus::detail::JsonWriter& writer,
                      const ebus::ProtocolInfo& info) {
  ebus::detail::writeTelegramTransaction(writer, info);
}

void writeTransaction(ebus::detail::JsonWriter& writer,
                      const Completion& completion) {
  ebus::detail::writeTelegramTransaction(writer, completion);
}

}  // namespace Telegram
#endif
