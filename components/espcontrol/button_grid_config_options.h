#pragma once

#include <string>
#include <string_view>

#include "config_field_decode.h"

inline bool cfg_option_token_present(const std::string &options, const char *name) {
  if (!name || !*name || options.empty()) return false;
  size_t start = 0;
  while (start <= options.length()) {
    size_t end = options.find(',', start);
    if (end == std::string::npos) end = options.length();
    if (options.compare(start, end - start, name) == 0) return true;
    start = end + 1;
  }
  return false;
}

inline std::string cfg_option_value(const std::string &options, const char *name) {
  if (!name || !*name || options.empty()) return "";
  const size_t length = std::string_view(name).size();
  size_t start = 0;
  while (start < options.size()) {
    size_t end = options.find(',', start);
    if (end == std::string::npos) end = options.size();
    if (end - start > length && options[start + length] == '=' &&
        options.compare(start, length, name, length) == 0) {
      const size_t value_start = start + length + 1;
      return decode_compact_field(options, value_start, end - value_start);
    }
    start = end + 1;
  }
  return "";
}
