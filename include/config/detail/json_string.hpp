// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

// Pure RFC 8259 JSON string escape decoder, exposed for host testing.
// ebus::detail::JsonReader::value() returns the raw escaped slice.
namespace config::detail {

inline bool parseHex4(std::string_view s, uint16_t& out) {
  if (s.size() < 4) return false;
  uint16_t val = 0;
  for (size_t i = 0; i < 4; ++i) {
    const char c = s[i];
    uint16_t digit = 0;
    if (c >= '0' && c <= '9') {
      digit = static_cast<uint16_t>(c - '0');
    } else if (c >= 'a' && c <= 'f') {
      digit = static_cast<uint16_t>(10 + (c - 'a'));
    } else if (c >= 'A' && c <= 'F') {
      digit = static_cast<uint16_t>(10 + (c - 'A'));
    } else {
      return false;
    }
    val = static_cast<uint16_t>((val << 4) | digit);
  }
  out = val;
  return true;
}

inline void appendUtf8(uint32_t cp, std::string& out) {
  if (cp <= 0x7F) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

inline bool decodeJsonString(std::string_view escaped, std::string& out,
                             bool reject_nul = true) {
  out.clear();
  out.reserve(escaped.size());

  for (size_t i = 0; i < escaped.size(); ++i) {
    const char c = escaped[i];
    if (c != '\\') {
      if (reject_nul && c == '\0') return false;
      out.push_back(c);
      continue;
    }
    if (i + 1 >= escaped.size()) return false;
    const char next = escaped[++i];
    switch (next) {
      case '"':
        out.push_back('"');
        break;
      case '\\':
        out.push_back('\\');
        break;
      case '/':
        out.push_back('/');
        break;
      case 'b':
        out.push_back('\b');
        break;
      case 'f':
        out.push_back('\f');
        break;
      case 'n':
        out.push_back('\n');
        break;
      case 'r':
        out.push_back('\r');
        break;
      case 't':
        out.push_back('\t');
        break;
      case 'u': {
        uint16_t unit = 0;
        if (i + 4 >= escaped.size() || !parseHex4(escaped.substr(i + 1, 4), unit)) {
          return false;
        }
        i += 4;
        uint32_t cp = unit;
        if (unit >= 0xD800 && unit <= 0xDBFF) {
          // High surrogate must be followed by a low surrogate \uDC00-\uDFFF.
          if (i + 6 >= escaped.size() || escaped[i + 1] != '\\' ||
              escaped[i + 2] != 'u') {
            return false;
          }
          uint16_t low = 0;
          if (!parseHex4(escaped.substr(i + 3, 4), low) || low < 0xDC00 ||
              low > 0xDFFF) {
            return false;
          }
          i += 6;
          cp = 0x10000 +
               ((static_cast<uint32_t>(unit - 0xD800) << 10) | (low - 0xDC00));
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
          return false;
        }
        if (reject_nul && cp == 0) return false;
        appendUtf8(cp, out);
        break;
      }
      default:
        return false;
    }
  }
  return true;
}

}  // namespace config::detail
