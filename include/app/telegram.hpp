// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#if defined(EBUS_INTERNAL)

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "ebus/callbacks.hpp"
#include "ebus/detail/json_writer.hpp"
#include "ebus/detail/protocol_limits.hpp"
#include "ebus/detail/telegram_request.hpp"
#include "ebus/detail/telegram_transaction.hpp"
#include "ebus/types.hpp"

namespace Telegram {

inline constexpr size_t max_hex_line_bytes =
    ebus::detail::max_telegram_request_hex_chars;
inline constexpr size_t max_telegram_bytes = max_hex_line_bytes / 2;

using Completion = ebus::detail::TelegramTransaction;

bool parseHex(std::string_view hex, uint8_t* payload, size_t capacity,
              size_t& payload_size, std::string_view& error);
uint32_t enqueueHex(std::string_view hex, std::string_view& error);

void copyCompletion(Completion& completion, const ebus::ProtocolInfo& info);
void writeFailure(ebus::detail::JsonWriter& writer, std::string_view reason);
void writeTransaction(ebus::detail::JsonWriter& writer,
                      const ebus::ProtocolInfo& info);
void writeTransaction(ebus::detail::JsonWriter& writer,
                      const Completion& completion);

}  // namespace Telegram

#endif
