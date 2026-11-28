#pragma once

#include <functional>

#include "display_command_queue.h"

namespace espcontrol {

struct RemoteNavigationCommand {
  std::function<bool()> apply;
  std::function<void()> on_success;
};

using RemoteNavigationQueue = DisplayCommandQueue<RemoteNavigationCommand, 8>;

}  // namespace espcontrol
