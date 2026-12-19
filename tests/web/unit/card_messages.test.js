"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");
const { prepareCardIds, syncCardIds, supportsMessage, messageAction, tapKey } =
  loadTypescriptTest("src/webserver/model/card_identity.ts");
const { rekeySubpageTriggers, rekeyTriggerCard } = loadTypescriptTest("src/webserver/model/trigger_card_id.ts");

test("messages migrate both page formats and backups independently of tap events", () => {
  const doc = { buttons: { 1: "light.room", 2: ";Folder;;;;;subpage", 3: "" },
    subpages: { 2: "B,1|:Room:::::subpage", 33: "~B,1|S,,Room,,,sensor.temp,°C,1,foo=1" },
    settings: { card_tap_events: "0" } };
  const saved = prepareCardIds(doc);
  assert.deepEqual(prepareCardIds(JSON.parse(JSON.stringify(saved))), saved);
  const keys = JSON.stringify(saved).match(/tid=[a-f0-9]{16}/g);
  assert.equal(new Set(keys).size, 4);
  assert.equal(saved.buttons[3], "");
  const button = { type: "", entity: "light.room", options: "" };
  syncCardIds(saved, [button], {});
  assert.ok(tapKey(button.options));
  assert.notEqual(rekeyTriggerCard(button).options, button.options);
  for (const page of Object.values(saved.subpages)) {
    const copy = rekeySubpageTriggers(page);
    assert.notEqual(copy, page);
    assert.equal(copy.replace(/tid=\w+/, "tid"), page.replace(/tid=\w+/, "tid"));
  }
  const moved = { ...saved, buttons: { 8: saved.buttons[1] }, settings: { button_order: "8b" } };
  assert.equal(prepareCardIds(moved).buttons[8], saved.buttons[1]);
});

test("message actions address the panel and exclude layouts without a line", () => {
  for (const type of ["push", "sensor", "subpage", "image", "timer", "climate", "weather"])
    assert.ok(supportsMessage({ type }));
  for (const type of ["", "back", "spacer", "clock", "wifi_qr_card"])
    assert.ok(!supportsMessage({ type }));
  assert.ok(!supportsMessage({ type: "media", sensor: "cover_art" }));
  assert.match(messageAction("kitchen-ab12", "aaaaaaaaaaaaaaaa"),
    /^action: esphome.kitchen_ab12_set_card_sublabel\ndata:\n  card_id: card_aaaaaaaaaaaaaaaa\n  message: .+\n  duration: 30$/);
});
