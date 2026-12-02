"use strict";

const assert = require("node:assert/strict");
const path = require("node:path");
const { test } = require("node:test");
const { loadTypeScriptModule } = require("../../../scripts/load_typescript_module");

const web = path.resolve(__dirname, "../../../src/webserver");
const { createCardRegistry } = loadTypeScriptModule(path.join(web, "application/card_registry.ts"));
const { registerAgendaCardType } = loadTypeScriptModule(path.join(web, "cards/agenda.ts"));
const { registerCalendarCardTypes } = loadTypeScriptModule(path.join(web, "cards/calendar.ts"));
const { cardTypePickerOptions, registryValue } = loadTypeScriptModule(path.join(web, "features/preview.ts"));

test("the card picker groups Agenda, Now, and Next under Calendar", () => {
  const registry = createCardRegistry();
  registerAgendaCardType(registry, {});
  registerCalendarCardTypes(registry, {}, {});

  for (const isSub of [false, true]) {
    const options = cardTypePickerOptions(registry.definitions, [], true, isSub, "agenda_next");
    assert.deepEqual(options.map(({ key, label }) => [key, label]), [
      ["agenda", "Calendar"],
      ["calendar", "Date & Time"],
    ]);
  }
  for (const type of ["agenda_now", "agenda_next"]) {
    assert.equal(registryValue(registry.definitions[type], "pickerKey", ""), "agenda");
  }
});

test("switching Calendar subtypes keeps the selected entity and supporting information", () => {
  const registry = createCardRegistry();
  const redraws = [];
  registerAgendaCardType(registry, {
    renderButtonSettings: () => redraws.push("settings"),
    renderPreview: () => redraws.push("preview"),
  });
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
    assert.deepEqual(mode.options, [["agenda", "Agenda"], ["agenda_now", "Now"], ["agenda_next", "Next"]]);
    mode.onChange.call({ value: nextType });
    assert.equal(button.type, nextType);
    assert.equal(button.icon, icon);
    assert.deepEqual(saved, { type: nextType, icon });
  }
  assert.equal(button.entity, "calendar.family");
  assert.equal(button.options, "supporting_information=time_range");
  assert.deepEqual(redraws, ["settings", "preview", "settings", "preview", "settings", "preview"]);
});
