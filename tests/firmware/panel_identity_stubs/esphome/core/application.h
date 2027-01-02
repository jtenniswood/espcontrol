#pragma once
#include "string_ref.h"
#include "esphome/core/version.h"

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2027, 1, 0)
extern "C" {
inline esphome::StringRef espcontrol_app_name{"original-panel-a1b2c3"};
inline esphome::StringRef espcontrol_app_friendly_name{"Original panel a1b2c3"};
}
namespace esphome {
struct Application {
  const StringRef &get_name() const { return espcontrol_app_name; }
  const StringRef &get_friendly_name() const { return espcontrol_app_friendly_name; }
};
inline Application App;
}
#else
namespace esphome {
struct Application {
  StringRef name{"original-panel-a1b2c3"};
  StringRef friendly{"Original panel a1b2c3"};
  const StringRef &get_name() const { return name; }
  const StringRef &get_friendly_name() const { return friendly; }
};
inline Application App;
}
#endif
