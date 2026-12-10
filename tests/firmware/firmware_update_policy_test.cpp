#include "espcontrol/firmware_update_policy.h"

#include <cstdlib>

int main() {
  using espcontrol::firmware::is_upgrade;
  if (!is_upgrade("v0.0.0-nightly.3", "v2.18.1") ||
      !is_upgrade("v0.0.0-nightly.4", "v2.16.0") ||
      !is_upgrade("v0.0.0-nightly.9", "v0.0.0-nightly.10") ||
      is_upgrade("v0.0.0-nightly.10", "v0.0.0-nightly.9") ||
      is_upgrade("v0.0.0-nightly.", "v2.18.1")) {
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
