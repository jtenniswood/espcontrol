#include <cassert>
#include <cstring>
#include <string>

#include "page_agenda.h"

using namespace espcontrol::pages;

int main() {
  AgendaSnapshot agenda;
  assert(agenda_parse("AG1\n50400\n2\nA|School holidays\n09:30|Café | PTO\n16:00|Team meeting\n", agenda));
  assert(agenda.count == 3 && agenda.more == 2 && agenda.seconds_to_midnight == 50400);
  assert(!agenda.rows[0].time[0]);
  assert(std::strcmp(agenda.rows[1].time, "09:30") == 0);
  assert(std::strcmp(agenda.rows[1].title, "Café | PTO") == 0);

  std::string long_title(95, 'a');
  long_title += "é";
  assert(agenda_parse("AG1\n1\n0\n23:59|" + long_title + "\n", agenda));
  assert(std::strlen(agenda.rows[0].title) == 95);

  assert(!agenda_parse("AG1\n90001\n0\n", agenda));
  assert(!agenda_parse("AG1\n30\n1\n", agenda));
  assert(!agenda_parse("AG1\n30\n0\n24:00|Wrong\n", agenda));
  assert(!agenda_parse("AG1\n30\n0\nA|1\nA|2\nA|3\nA|4\n", agenda));
  assert(agenda.count == 1);
  assert(agenda_parse("AG1\n0\n0", agenda) && !agenda.count);
  assert(agenda_entity_valid("calendar.family_events"));
  assert(!agenda_entity_valid("calendar."));
  assert(!agenda_entity_valid("calendar.family'"));
  assert(!agenda_entity_valid("sensor.date"));
}
