#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <utility>

namespace espcontrol {

struct RemoteNavigationCommand {
  std::function<bool()> apply;
  std::function<void()> on_success;
};

// Accept commands in order and hand them to the display owner by value.
// Applying commands and delivering their results happen outside the queue lock.
class RemoteNavigationQueue {
 public:
  static constexpr std::size_t CAPACITY = 8;

  bool post(RemoteNavigationCommand command) {
    const std::lock_guard lock(mutex_);
    if (closed_ || size_ == CAPACITY) return false;
    commands_[(head_ + size_) % CAPACITY] = std::move(command);
    ++size_;
    pending_.store(true, std::memory_order_release);
    return true;
  }

  RemoteNavigationCommand take() {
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
  std::array<RemoteNavigationCommand, CAPACITY> commands_{};
  std::size_t head_{0};
  std::size_t size_{0};
  bool closed_{false};
};

}  // namespace espcontrol
