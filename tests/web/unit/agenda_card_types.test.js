"use strict";

const assert = require("node:assert/strict");
const path = require("node:path");
const { test } = require("node:test");
const { loadTypeScriptModule } = require("../../../scripts/load_typescript_module");

const web = path.resolve(__dirname, "../../../src/webserver");
const { createCardRegistry } = loadTypeScriptModule(path.join(web, "application/card_registry.ts"));
const { registerAgendaCardType } = loadTypeScriptModule(path.join(web, "cards/agenda.ts"));
const { registerFamilyCalendarCard } = loadTypeScriptModule(path.join(web, "cards/family_calendar.ts"));
const { registerCalendarCardTypes } = loadTypeScriptModule(path.join(web, "cards/calendar.ts"));
const { cardTypePickerOptions, registryValue } = loadTypeScriptModule(path.join(web, "features/preview.ts"));
const { CARD_SIZE_DEFINITIONS, CARD_SIZE_SINGLE } = loadTypeScriptModule(path.join(web, "model/grid.ts"));

test("the card picker groups Agenda, Now, Next, and the full-screen Calendar", () => {
  const registry = createCardRegistry();
  registerAgendaCardType(registry, {});
  registerCalendarCardTypes(registry, {}, {});
  registerFamilyCalendarCard(registry, {}, {}, () => true, () => false);

  for (const isSub of [false, true]) {
    const options = cardTypePickerOptions(registry.definitions, [], false, isSub, "family_calendar");
    assert.deepEqual(options.map(({ key, label }) => [key, label]), [
      ["agenda", "Calendar"],
      ["calendar", "Date & Time"],
    ]);
  }
  for (const type of ["agenda_now", "agenda_next", "family_calendar"]) {
    assert.equal(registryValue(registry.definitions[type], "pickerKey", ""), "agenda");
  }
});

test("switching Calendar subtypes keeps the selected entity and supporting information", () => {
  const registry = createCardRegistry();
  const redraws = [];
  registerAgendaCardType(registry, {
    renderButtonSettings: () => redraws.push("settings"),
    renderPreview: () => redraws.push("preview"),
  }, () => true);
  const button = registry.definitions.agenda_now.defaultConfig();
  button.entity = "calendar.family";
  button.options = "supporting_information=time_range";
  const saved = {};
  let mode;
  const helpers = {
    renderCardModeSelector: (_panel, _button, _helpers, metadata) => { mode = metadata.mode; },
    renderCardEntityField: (_panel, card) => {
      assert.equal(card.entity, "calendar.family");
      return { input: {} };
    },
    requireEntityDomain() {},
    selectField: (_label, _id, _choices, value) => {
      assert.equal(value, "time_range");
      return { field: {} };
    },
    saveField: (key, value) => { saved[key] = value; },
  };
  const panel = { appendChild() {} };
  for (const [nextType, icon] of [["agenda", "Auto"], ["agenda_next", "Event Upcoming"], ["agenda_now", "Calendar Check"]]) {
    registry.definitions[button.type].renderSettings(panel, button, 1, helpers);
    assert.equal(mode.value, button.type);
    assert.deepEqual(mode.options, [["agenda", "Agenda"], ["agenda_now", "Now"], ["agenda_next", "Next"], ["family_calendar", "Calendar"]]);
    mode.onChange.call({ value: nextType });
    assert.equal(button.type, nextType);
    assert.equal(button.icon, icon);
    assert.deepEqual(saved, { type: nextType, icon });
  }
  assert.equal(button.entity, "calendar.family");
  assert.equal(button.options, "supporting_information=time_range");
  assert.deepEqual(redraws, ["settings", "preview", "settings", "preview", "settings", "preview"]);
});

test("Agenda shows events for every expanded size and adds an icon on taller cards", () => {
  const registry = createCardRegistry();
  registerAgendaCardType(registry, {});
  for (const { size, rowSpan, colSpan } of CARD_SIZE_DEFINITIONS) {
    const preview = registry.definitions.agenda.renderPreview({}, { cardSize: size });
    assert.equal(preview.iconHtml.includes("School holidays"), rowSpan > 1 || colSpan > 1);
    assert.equal(preview.iconHtml.includes("mdi-calendar"), rowSpan > 1);
    assert.equal((preview.iconHtml.match(/class="sp-agenda-time"/g) || []).length, rowSpan > 1 || colSpan > 1 ? 3 : 0);
    if (rowSpan > 1 || colSpan > 1) {
      assert.match(preview.iconHtml, /School holidays<\/span><span class="sp-agenda-time">All day/);
      assert.match(preview.iconHtml, />Today<.*School holidays.*>Tomorrow<.*Football practice/);
    }
    assert.equal(preview.iconHtml.includes("sp-agenda-horizontal"), rowSpan === 1 && colSpan > 1);
    assert.doesNotMatch(preview.iconHtml, /\+\d+ more/);
  }
});

test("single-slot Now and Next show the selected supporting information", () => {
  const registry = createCardRegistry();
  registerAgendaCardType(registry, {});
  for (const [type, countdown, timeRange] of [
    ["agenda_now", "32 min left", "09:30 - 10:30"],
    ["agenda_next", "In 23 min", "16:00 - 17:00"],
  ]) {
    const card = registry.definitions[type];
    for (const [options, expected] of [
      ["", countdown],
      ["supporting_information=time_range", timeRange],
      ["supporting_information=off", ""],
    ]) {
      const { labelHtml, buttonClass } = card.renderPreview({ options }, { cardSize: CARD_SIZE_SINGLE });
      const sublabels = [...labelHtml.matchAll(/class="sp-card-sublabel">([^<]*)</g)];
      assert.deepEqual(sublabels.map(match => match[1]), expected ? [expected] : []);
      assert.equal(buttonClass, expected ? "sp-calendar-single sp-calendar-single-detail" : "sp-calendar-single");
    }
  }
});
