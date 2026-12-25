// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#if defined(EBUS_INTERNAL)

#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <string_view>

#ifndef EBUS_STRING_POOL_BUFFER_SIZE
#define EBUS_STRING_POOL_BUFFER_SIZE 2048
#endif

#ifndef EBUS_STRING_POOL_MAX_STRINGS
#define EBUS_STRING_POOL_MAX_STRINGS 255
#endif

class StringPool {
 public:
  static StringPool& instance();

  uint16_t intern(std::string_view str) {
    if (str.empty() || str.size() > 255) return 0;
    std::lock_guard<std::mutex> lock(mutex_);

    for (uint16_t i = 0; i < count_; i++) {
      if (lengths_[i] == str.size() &&
          std::memcmp(buffer_ + offsets_[i], str.data(), str.size()) == 0) {
        return i + 1;
      }
    }

    if (count_ >= max_strings_ ||
        buffer_offset_ + str.size() + 1 > buffer_size_)
      return 0;

    std::memcpy(buffer_ + buffer_offset_, str.data(), str.size());
    buffer_[buffer_offset_ + str.size()] = '\0';
    offsets_[count_] = buffer_offset_;
    lengths_[count_] = str.size();
    buffer_offset_ += str.size() + 1;
    return static_cast<uint16_t>(count_++ + 1);
  }

  std::string_view lookup(uint16_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id == 0 || id > count_) return {};
    const uint16_t idx = id - 1;
    return std::string_view(buffer_ + offsets_[idx], lengths_[idx]);
  }

  uint16_t count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
  }

 private:
  static constexpr size_t max_strings_ = EBUS_STRING_POOL_MAX_STRINGS;
  static constexpr size_t buffer_size_ = EBUS_STRING_POOL_BUFFER_SIZE;
  static_assert(max_strings_ > 0 &&
                    max_strings_ <= std::numeric_limits<uint16_t>::max(),
                "StringPool IDs support between 1 and 65535 strings.");
  static_assert(buffer_size_ > 0 &&
                    buffer_size_ <= std::numeric_limits<uint16_t>::max(),
                "StringPool buffer size must fit in its 16-bit offsets.");

  mutable std::mutex mutex_;
  char buffer_[buffer_size_]{};
  uint16_t offsets_[max_strings_]{};
  uint8_t lengths_[max_strings_]{};
  uint16_t count_ = 0;
  uint16_t buffer_offset_ = 0;
};

#endif
