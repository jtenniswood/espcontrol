#include <cassert>
#include <cstring>
#include <string>

#include "page_agenda.h"

using namespace espcontrol::pages;

int main() {
  AgendaSnapshot agenda;
  assert(agenda_parse("AG4\n50400\n2\n1920||09:30|10:15|Café | PTO\n3600|T|16:00|17:00|Team meeting\nA|School holidays\n09:30|Café | PTO\n16:00|Team meeting\n", agenda));
  assert(agenda.count == 3 && agenda.more == 2 && agenda.seconds_to_boundary == 50400);
  assert(agenda.now.present);
  assert(std::strcmp(agenda.now.title, "Café | PTO") == 0);
  assert(agenda.next.present && std::strcmp(agenda.next.title, "Team meeting") == 0);
  assert(!agenda.rows[0].time[0]);
  char detail[AGENDA_DETAIL_CAPACITY];
  agenda_format_detail(detail, sizeof(detail), agenda.now, true, false, 100, 100, nullptr);
  assert(std::strcmp(detail, "09:30 - 10:15 · 32 min left") == 0);
  agenda_format_detail(detail, sizeof(detail), agenda.now, true, true, UINT32_MAX - 200, 60000, nullptr);
  assert(std::strcmp(detail, "09:30 - 10:15\n31 min left") == 0);
  assert(agenda_next_minute(agenda.now, 100, 500) == 59600);
  assert(!agenda_next_minute(agenda.next, 100, 500));
  agenda_format_detail(detail, sizeof(detail), agenda.next, false, true, 100, 100, nullptr);
  assert(std::strcmp(detail, "Tomorrow\n16:00 - 17:00") == 0);
  assert(std::strcmp(agenda.rows[1].time, "09:30") == 0);
  assert(std::strcmp(agenda.rows[1].title, "Café | PTO") == 0);

  std::string long_title(95, 'a');
  long_title += "é";
  assert(agenda_parse("AG4\n1\n0\n-\n-\n23:59|" + long_title + "\n", agenda));
  assert(std::strlen(agenda.rows[0].title) == 95);

  assert(!agenda_parse("AG4\n90001\n0\n", agenda));
  assert(!agenda_parse("AG4\n30\n1\n-\n-\n", agenda));
  assert(!agenda_parse("AG4\n30\n0\n-\n-\n24:00|Wrong\n", agenda));
  assert(!agenda_parse("AG4\n30\n0\n-\n-\nA|1\nA|2\nA|3\nA|4\n", agenda));
  assert(agenda.count == 1);
  assert(agenda_parse("AG4\n0\n0\n-\n-", agenda) && !agenda.count);
  assert(!agenda.now.present && !agenda.next.present);
  assert(agenda_parse("AG4\n1800\n0\n1800||A||Holiday\n3600|T|A||Trip", agenda));
  assert(agenda.now.present && std::strcmp(agenda.now.title, "Holiday") == 0);
  assert(agenda.next.present && std::strcmp(agenda.next.title, "Trip") == 0);
  assert(!agenda_parse("AG4\n1800\n0\nmissing title separator\n-", agenda));
  assert(!agenda_parse("AG4\n1800\n0\n0||A|\n-", agenda));
  assert(!agenda_parse("AG4\n1800\n0\n0|abcdx|12:00|13:00|Bad day\n-", agenda));
  assert(agenda_parse("AG4\n1380\n0\n-\n1380||16:00|17:00|Next", agenda));
  agenda_format_detail(detail, sizeof(detail), agenda.next, false, false, 0, 0, nullptr);
  assert(std::strcmp(detail, "16:00 - 17:00 · In 23 min") == 0);
  assert(agenda_entity_valid("calendar.family_events"));
  assert(!agenda_entity_valid("calendar."));
  assert(!agenda_entity_valid("calendar.family'"));
  assert(!agenda_entity_valid("sensor.date"));
}
