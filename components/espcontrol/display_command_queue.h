#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <mutex>
#include <utility>

namespace espcontrol {

// Accept commands in order and hand them to the consumer by value.
// Applying commands and delivering their results happen outside the queue lock.
template<typename Command, std::size_t Capacity>
class DisplayCommandQueue {
 public:
  static constexpr std::size_t CAPACITY = Capacity;

  bool post(Command command) {
    const std::lock_guard lock(mutex_);
    if (closed_ || size_ == CAPACITY) return false;
    commands_[(head_ + size_) % CAPACITY] = std::move(command);
    ++size_;
    pending_.store(true, std::memory_order_release);
    return true;
  }

  Command take() {
    if (!pending_.load(std::memory_order_acquire)) return {};
    const std::lock_guard lock(mutex_);
    if (size_ == 0) return {};
    auto command = std::move(commands_[head_]);
    head_ = (head_ + 1) % CAPACITY;
    if (--size_ == 0) pending_.store(false, std::memory_order_release);
    return command;
  }

  void close() {
    const std::lock_guard lock(mutex_);
    closed_ = true;
    commands_ = {};
    size_ = 0;
    pending_.store(false, std::memory_order_release);
  }

 private:
  std::mutex mutex_;
  std::atomic<bool> pending_{false};
  std::array<Command, CAPACITY> commands_{};
  std::size_t head_{0};
  std::size_t size_{0};
  bool closed_{false};
};

}  // namespace espcontrol
