#pragma once

#include <cstddef>
#include <cstring>
#include <string>

namespace esphome {

class StringRef {
 public:
  explicit StringRef(const char *value)
      : value_(value ? value : ""), size_(value ? std::strlen(value) : 0) {}
  StringRef(const char *value, size_t size) : value_(value ? value : ""), size_(size) {}
  explicit StringRef(const std::string &value) : value_(value.c_str()), size_(value.size()) {}

  const char *c_str() const { return value_; }
  size_t size() const { return size_; }
  bool empty() const { return size_ == 0; }
  bool operator==(const char *other) const {
    return size_ == std::strlen(other) && std::memcmp(value_, other, size_) == 0;
  }

 private:
  const char *value_;
  size_t size_;
};

}  // namespace esphome
