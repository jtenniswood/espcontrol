"""Exercise one-time card appearance defaults against queued preferences."""
from pathlib import Path
import json
import os
import subprocess
import tempfile

import yaml

ROOT = Path(__file__).resolve().parents[2]
class Loader(yaml.SafeLoader):
    pass

Loader.add_constructor("!lambda", lambda loader, node: loader.construct_scalar(node))
config = yaml.load((ROOT / "common/config/display.yaml").read_text(), Loader=Loader)
selector = next(item for item in config["select"] if item.get("id") == "card_curve_select")
assert selector["initial_option"] == "Medium" and selector["restore_value"]
marker = next(item for item in config["globals"] if item["id"] == "card_curve_medium_default_migrated")
assert marker["restore_value"] and marker["initial_value"] == "false"
chevron = next(item for item in config["switch"] if item["id"] == "subpage_chevrons_enabled")
assert chevron["restore_mode"] == "RESTORE_DEFAULT_OFF"
chevron_marker = next(item for item in config["globals"] if item["id"] == "subpage_chevron_default_off_migrated")
assert chevron_marker["restore_value"] and chevron_marker["initial_value"] == "false"
boot = next(item for item in config["esphome"]["on_boot"]
            if "card_curve_medium_default_migrated" in str(item))
body = boot["then"][0]["lambda"]
for slug in json.loads((ROOT / "devices/manifest.json").read_text())["devices"]:
    device = yaml.load((ROOT / "devices" / slug / "device/sensors.yaml").read_text(), Loader=Loader)
    phases = [phase for phase in device.get("esphome", {}).get("on_boot", [])
              if "page_native_device_start(" in str(phase)]
    assert len(phases) == 1, slug
    assert boot["priority"] > phases[0]["priority"], slug

fixture = r'''
#include <cassert>
#include <optional>
#include <string>
struct Preferences {
  std::string saved, pending;
  bool curve_migrated = false;
  bool chevron_migrated = false;
  bool saved_chevron = false;
  std::optional<bool> pending_curve_marker, pending_chevron_marker, pending_chevron;
  int syncs = 0;
  void sync() {
    if (!pending.empty()) { saved = pending; pending.clear(); }
    if (pending_curve_marker) curve_migrated = *pending_curve_marker;
    if (pending_chevron_marker) chevron_migrated = *pending_chevron_marker;
    if (pending_chevron) saved_chevron = *pending_chevron;
    pending_curve_marker.reset();
    pending_chevron_marker.reset();
    pending_chevron.reset();
    ++syncs;
  }
} *global_preferences;
struct Marker {
  bool value;
  std::optional<bool> &pending;
  void update() { pending = value; }
} *card_curve_medium_default_migrated, *subpage_chevron_default_off_migrated;
struct ChevronSwitch {
  bool state;
  void turn_off() {
    state = false;
    global_preferences->pending_chevron = false;
  }
} *subpage_chevrons_enabled;
struct Selector {
  std::string state;
  struct Call {
    Selector *target;
    std::string option;
    void set_option(const char *value) { option = value; }
    void perform() { target->state = option; global_preferences->pending = option; }
  };
  Call make_call() { return {this, {}}; }
} *card_curve_select;
bool &resolve(Marker *value) { return value->value; }
Selector &resolve(Selector *value) { return *value; }
ChevronSwitch &resolve(ChevronSwitch *value) { return *value; }
#define id(name) resolve(name)
void migrate() {
__PRODUCTION_BODY__
}
void boot(Preferences &prefs) {
  global_preferences = &prefs;
  Marker curve_marker{prefs.curve_migrated, prefs.pending_curve_marker};
  Marker chevron_marker{prefs.chevron_migrated, prefs.pending_chevron_marker};
  Selector selector{prefs.saved.empty() ? "__INITIAL_OPTION__" : prefs.saved};
  ChevronSwitch chevron{prefs.saved_chevron};
  card_curve_medium_default_migrated = &curve_marker;
  subpage_chevron_default_off_migrated = &chevron_marker;
  card_curve_select = &selector;
  subpage_chevrons_enabled = &chevron;
  migrate();
  assert(selector.state == prefs.saved);
  assert(chevron.state == prefs.saved_chevron);
}
int main() {
  // New panels and upgrades from every previous choice migrate before drawing.
  for (const char *old : {"", "Small", "Medium", "Large"}) {
    Preferences prefs;
    prefs.saved = old;
    boot(prefs);
    assert(prefs.saved == "Medium" && prefs.curve_migrated && prefs.syncs == 1);
    assert(!prefs.saved_chevron && prefs.chevron_migrated);
    // Simulate a later user's saved choice, then multiple restarts/upgrades.
    for (const char *choice : {"Small", "Large", "Medium"}) {
      prefs.saved = choice;
      boot(prefs); boot(prefs);
      assert(prefs.saved == choice && prefs.syncs == 1);
    }
  }
  // Upgrade a panel that already saved On when the switch only affected the preview.
  Preferences upgraded;
  upgraded.saved = "Large";
  upgraded.curve_migrated = true;
  upgraded.saved_chevron = true;
  boot(upgraded);
  assert(!upgraded.saved_chevron && upgraded.chevron_migrated && upgraded.syncs == 1);
  assert(upgraded.saved == "Large");
  for (bool choice : {true, false}) {
    upgraded.saved_chevron = choice;
    boot(upgraded); boot(upgraded);
    assert(upgraded.saved_chevron == choice && upgraded.syncs == 1);
  }
}
'''.replace("__PRODUCTION_BODY__", body).replace("__INITIAL_OPTION__", selector["initial_option"])
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "migration.cpp"
    binary = Path(directory) / "migration"
    source.write_text(fixture)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("Appearance defaults: Medium curve and off chevrons apply once before grid setup. Later choices survive restarts.")
