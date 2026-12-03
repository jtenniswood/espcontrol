#include "family_calendar_bench.h"

#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
#include <charconv>
#include <cstdio>
#include <string_view>

#include "esp_attr.h"
#include "esp_system.h"
#include "esphome/core/defines.h"
#if defined(USE_ESP32_CRASH_HANDLER) && defined(ESPCONTROL_UI_PROFILE_GUITION_ESP32_P4_JC8012P4A1_V3)
#include "esphome/components/esp32/crash_handler.h"
#endif

namespace espcontrol::family_calendar::bench {
namespace {
constexpr uint32_t TRACE_SIGNATURE = 0x43425431;
constexpr uint32_t CRASH_SIGNATURE = 0x43424331;
constexpr size_t BACKTRACE_DEPTH = 8;
struct Trace {
  uint32_t signature;
  Calendar calendar;
  Drawing drawing;
  Transfer transfer;
};

struct CrashBoot {
  uint32_t signature;
  uint32_t trace_signature;
  Calendar calendar;
  Drawing drawing;
  Transfer transfer;
  esp_reset_reason_t reason;
  uint32_t address[2][BACKTRACE_DEPTH];
  uint8_t count[2];
};

RTC_NOINIT_ATTR volatile Trace retained;
RTC_NOINIT_ATTR volatile CrashBoot crash_boot;
Trace previous{};
esp_reset_reason_t reset_reason = ESP_RST_UNKNOWN;
bool recovered_crash{false};

#if defined(USE_ESP32_CRASH_HANDLER) && defined(ESPCONTROL_UI_PROFILE_GUITION_ESP32_P4_JC8012P4A1_V3)
bool collecting_backtrace{false};

void collect_backtrace(const char *tag, const char *line) {
  if (!collecting_backtrace || std::string_view(tag) != esphome::esp32::CRASH_LOG_TAG) return;
  std::string_view text(line);
  if (text.find("addr2line -pfiaC") == text.npos) return;
  const auto core = text.find("Other core:") != text.npos ? 1 : 0;
  uint8_t count = 0;
  while (count < BACKTRACE_DEPTH) {
    const auto start = text.find("0x");
    if (start == text.npos || text.size() - start < 10) break;
    const auto *hex = text.data() + start + 2;
    uint32_t address = 0;
    if (std::from_chars(hex, hex + 8, address, 16).ptr == hex + 8)
      crash_boot.address[core][count++] = address;
    text.remove_prefix(start + 10);
  }
  crash_boot.count[core] = count;
}
#endif

const char *label(Calendar stage) {
  switch (stage) {
    case Calendar::IDLE: return "idle";
    case Calendar::OPENING: return "opening";
    case Calendar::OPEN: return "open";
    case Calendar::REQUEST: return "request";
    case Calendar::REPLY: return "reply";
    case Calendar::DECODED: return "decoded";
    case Calendar::UPDATED: return "updated";
    case Calendar::CLOSED: return "closed";
  }
  return "unknown";
}

const char *label(Drawing stage) {
  switch (stage) {
    case Drawing::IDLE: return "idle";
    case Drawing::DRAWING: return "drawing";
    case Drawing::QUEUED: return "queued";
    case Drawing::REFRESH_COMPLETE: return "refresh-complete";
  }
  return "unknown";
}

const char *label(Transfer stage) {
  switch (stage) {
    case Transfer::IDLE: return "idle";
    case Transfer::SUBMIT: return "submit";
    case Transfer::WAIT: return "wait";
    case Transfer::COMPLETE: return "complete";
  }
  return "unknown";
}
}  // namespace

void capture_boot() {
  recovered_crash = false;
  previous = {};
  reset_reason = esp_reset_reason();
  if (retained.signature == TRACE_SIGNATURE)
    previous = {TRACE_SIGNATURE, retained.calendar, retained.drawing, retained.transfer};
#if defined(USE_ESP32_CRASH_HANDLER) && defined(ESPCONTROL_UI_PROFILE_GUITION_ESP32_P4_JC8012P4A1_V3)
  const bool crash_data = esphome::esp32::crash_handler_has_data();
#else
  const bool crash_data = false;
#endif
  if (crash_data) {
    // The 10-inch V3 clears the saved crash and reboots again before its
    // network logging starts. Retain the original checkpoint for that boot.
    crash_boot.trace_signature = previous.signature;
    crash_boot.calendar = previous.calendar;
    crash_boot.drawing = previous.drawing;
    crash_boot.transfer = previous.transfer;
    crash_boot.reason = reset_reason;
    crash_boot.count[0] = 0;
    crash_boot.count[1] = 0;
    crash_boot.signature = CRASH_SIGNATURE;
  } else {
    if (reset_reason == ESP_RST_SW && crash_boot.signature == CRASH_SIGNATURE) {
      previous = {crash_boot.trace_signature, crash_boot.calendar, crash_boot.drawing, crash_boot.transfer};
      reset_reason = crash_boot.reason;
      recovered_crash = true;
    }
    crash_boot.signature = 0;
  }
  retained.calendar = Calendar::IDLE;
  retained.drawing = Drawing::IDLE;
  retained.transfer = Transfer::IDLE;
  retained.signature = TRACE_SIGNATURE;
}

void capture_backtrace() {
#if defined(USE_ESP32_CRASH_HANDLER) && defined(ESPCONTROL_UI_PROFILE_GUITION_ESP32_P4_JC8012P4A1_V3)
  if (crash_boot.signature != CRASH_SIGNATURE) return;
  collecting_backtrace = true;
  esphome::esp32::crash_handler_log();
  collecting_backtrace = false;
#endif
}

void capture_log(const char *tag, const char *message) {
#if defined(USE_ESP32_CRASH_HANDLER) && defined(ESPCONTROL_UI_PROFILE_GUITION_ESP32_P4_JC8012P4A1_V3)
  collect_backtrace(tag, message);
#else
  (void) tag;
  (void) message;
#endif
}

std::string previous_boot_report() {
  char report[132];
  std::snprintf(report, sizeof(report), "reset=%u recovery=%s trace=%s calendar=%s draw=%s transfer=%s",
                static_cast<unsigned>(reset_reason), recovered_crash ? "second-boot" : "direct",
                previous.signature ? "retained" : "none",
                label(previous.calendar), label(previous.drawing), label(previous.transfer));
  std::string message(report);
  if (recovered_crash) {
    for (int core = 0; core < 2; ++core) {
      const auto count = crash_boot.count[core];
      if (!count || count > BACKTRACE_DEPTH) continue;
      message += core ? " other=" : " stack=";
      for (int index = 0; index < count; ++index) {
        if (index) message += ',';
        char address[9];
        std::snprintf(address, sizeof(address), "%08x", static_cast<unsigned>(crash_boot.address[core][index]));
        message += address;
      }
    }
  }
  return message;
}

void record(Calendar stage) { retained.calendar = stage; }
void record(Drawing stage) { retained.drawing = stage; }
void record(Transfer stage) { retained.transfer = stage; }

}  // namespace espcontrol::family_calendar::bench
#endif
