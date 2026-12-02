#include <cassert>
#include <cstring>
#include <string>

#include "page_agenda.h"

using namespace espcontrol::pages;

int main() {
  AgendaSnapshot agenda;
  assert(agenda_parse("AG2\n50400\n2\n09:30-10:15|Café | PTO\n03/12 16:00-17:00|Team meeting\nA|School holidays\n09:30|Café | PTO\n16:00|Team meeting\n", agenda));
  assert(agenda.count == 3 && agenda.more == 2 && agenda.seconds_to_boundary == 50400);
  assert(agenda.now.present && std::strcmp(agenda.now.time, "09:30-10:15") == 0);
  assert(std::strcmp(agenda.now.title, "Café | PTO") == 0);
  assert(agenda.next.present && std::strcmp(agenda.next.time, "03/12 16:00-17:00") == 0);
  assert(!agenda.rows[0].time[0]);
  assert(std::strcmp(agenda.rows[1].time, "09:30") == 0);
  assert(std::strcmp(agenda.rows[1].title, "Café | PTO") == 0);

  std::string long_title(95, 'a');
  long_title += "é";
  assert(agenda_parse("AG2\n1\n0\n-\n-\n23:59|" + long_title + "\n", agenda));
  assert(std::strlen(agenda.rows[0].title) == 95);

  assert(!agenda_parse("AG2\n90001\n0\n", agenda));
  assert(!agenda_parse("AG2\n30\n1\n-\n-\n", agenda));
  assert(!agenda_parse("AG2\n30\n0\n-\n-\n24:00|Wrong\n", agenda));
  assert(!agenda_parse("AG2\n30\n0\n-\n-\nA|1\nA|2\nA|3\nA|4\n", agenda));
  assert(agenda.count == 1);
  assert(agenda_parse("AG2\n0\n0\n-\n-", agenda) && !agenda.count);
  assert(!agenda.now.present && !agenda.next.present);
  assert(agenda_parse("AG2\n1800\n0\nA|Holiday\n03/12 A|Trip", agenda));
  assert(agenda.now.present && !agenda.now.time[0]);
  assert(agenda.next.present && std::strcmp(agenda.next.time, "03/12 A") == 0);
  assert(!agenda_parse("AG2\n1800\n0\n09:30-25:30|Invalid\n-", agenda));
  assert(agenda_entity_valid("calendar.family_events"));
  assert(!agenda_entity_valid("calendar."));
  assert(!agenda_entity_valid("calendar.family'"));
  assert(!agenda_entity_valid("sensor.date"));
}
