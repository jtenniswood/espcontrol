#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace espcontrol::backup {
inline constexpr const char* BACKUP_CARD_KEYS[] = {
    "\"entity\":", ",\"label\":", ",\"icon\":", ",\"icon_on\":", ",\"sensor\":",
    ",\"unit\":", ",\"type\":", ",\"precision\":", ",\"options\":"};

// The HTTP sink consumes borrowed spans immediately. Keep support for callers
// that take owning strings, with the same 1 KiB maximum per emitted span.
template<typename Sink>
bool write_backup_span(std::string_view text, Sink& sink) {
  if constexpr (std::is_invocable_r_v<bool, Sink&, std::string_view>)
    return sink(text);
  else
    return sink(std::string(text));
}

template<typename Sink>
bool write_backup_json_string(std::string_view value, Sink& sink) {
  if (value.empty()) return sink("\"\"");
  if (!sink("\"")) return false;
  constexpr char HEX[] = "0123456789abcdef";
  size_t start = 0;
  for (size_t i = 0; i < value.size(); ++i) {
    const unsigned char byte = value[i];
    if (byte >= 0x20 && byte != '"' && byte != '\\') {
      if (i + 1 - start == 1024) {
        if (!write_backup_span(value.substr(start, 1024), sink)) return false;
        start = i + 1;
      }
      continue;
    }
    if (i > start && !write_backup_span(value.substr(start, i - start), sink)) return false;
    if (byte < 0x20) {
      const char escape[] = {'\\', 'u', '0', '0', HEX[byte >> 4], HEX[byte & 15]};
      if (!write_backup_span({escape, sizeof(escape)}, sink)) return false;
    } else if (!sink(byte == '"' ? "\\\"" : "\\\\")) {
      return false;
    }
    start = i + 1;
  }
  return (start == value.size() || write_backup_span(value.substr(start), sink)) && sink("\"");
}

// Emit the original document without retaining an expanded base64 copy.
template<typename Sink>
bool write_backup_base64(const uint8_t* document, size_t size, Sink& sink) {
  if (!document && size) return false;
  constexpr char BASE64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string encoded;
  encoded.reserve(1024);
  for (size_t i = 0; i < size; i += 3) {
    const uint32_t value = (uint32_t(document[i]) << 16) |
        (i + 1 < size ? uint32_t(document[i + 1]) << 8 : 0) |
        (i + 2 < size ? document[i + 2] : 0);
    encoded += BASE64[(value >> 18) & 63];
    encoded += BASE64[(value >> 12) & 63];
    encoded += i + 1 < size ? BASE64[(value >> 6) & 63] : '=';
    encoded += i + 2 < size ? BASE64[value & 63] : '=';
    if (encoded.size() == 1024) {
      if (!sink(encoded)) return false;
      encoded.clear();
    }
  }
  return encoded.empty() || sink(encoded);
}
}  // namespace espcontrol::backup
