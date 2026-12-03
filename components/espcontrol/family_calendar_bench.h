#pragma once

#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
#include <cstdint>
#include <string>

namespace espcontrol::family_calendar::bench {

enum class Calendar : uint32_t { IDLE, OPENING, OPEN, REQUEST, REPLY, DECODED, UPDATED, CLOSED };
enum class Drawing : uint32_t { IDLE, DRAWING, QUEUED, REFRESH_COMPLETE };
enum class Transfer : uint32_t { IDLE, SUBMIT, WAIT, COMPLETE };

void capture_boot();
void capture_backtrace();
void capture_log(const char *tag, const char *message);
std::string previous_boot_report();
void record(Calendar stage);
void record(Drawing stage);
void record(Transfer stage);

}  // namespace espcontrol::family_calendar::bench
#endif
