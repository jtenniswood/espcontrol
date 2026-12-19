const test = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");
const { loadTypeScriptModule } = require("../../../scripts/load_typescript_module");
const load = name => loadTypeScriptModule(path.resolve(__dirname, "../../../src/webserver/model", name));
const { prepareTapIds, tapKey, tapsEnabled, interactiveCard } = load("card_taps.ts");
const { rekeySubpageTriggers, rekeyTriggerCard } = load("trigger_card_id.ts");
const { parseRawButtonConfig } = load("card.ts");
const { encodePanelPageDocument, decodePanelPageDocument } = load("panel_config_conversion.ts");
const { encodePanelConfig, decodePanelConfig } = load("panel_config.ts");
const source = () => ({
  deviceProfile: "test", settings: { button_order: "1,2,3,4" },
  buttons: { 1: "switch.one;Kitchen", 2: ";Rooms;;;;;subpage", 3: "~,More,,,,,subpage", 4: "weather.home;Daily;;;;;weather" },
  subpages: { 2: "B,1|light.one:Light", 3: "~B,1,2|,switch.one,Kitchen%2C%20TV,,,,,,confirm_on|S,sensor.one,Value" }
});
const key = raw => tapKey(parseRawButtonConfig(raw).options);
const ids = doc => [...JSON.stringify(doc).matchAll(/tid=([a-f0-9]{16})/g)].map(m => m[1]);

test("one switch assigns stable unique IDs to both encodings, leaving information cards untouched", () => {
  const old = source();
  assert.equal(tapsEnabled(old), false);
  assert.equal(prepareTapIds(old), old);
  const on = prepareTapIds({ ...old, settings: { ...old.settings, card_tap_events: "1" } });
  assert.equal(new Set(ids(on)).size, 5);
  assert.equal(on.buttons[4], old.buttons[4]);
  assert.match(on.subpages[3], /Kitchen%2C%20TV,,,,,,confirm_on%2Ctid=.*\|S,sensor.one,Value$/);
  assert.deepEqual(prepareTapIds(on), on);
  for (const restored of [decodePanelConfig(encodePanelConfig(on)), decodePanelPageDocument(encodePanelPageDocument(on))]) {
    assert.equal(tapsEnabled(restored), true);
    assert.deepEqual(ids(prepareTapIds(restored)).sort(), ids(on).sort());
  }
  const off = { ...on, settings: {}, buttons: { ...on.buttons, 5: "switch.added" } };
  assert.equal(prepareTapIds(off), off);
  const again = prepareTapIds({ ...off, settings: on.settings });
  assert.equal(key(again.buttons[1]), key(on.buttons[1]));
  assert.ok(key(again.buttons[5]));
});

test("copies get fresh IDs and moves and edits preserve the originals", () => {
  const doc = prepareTapIds({ ...source(), settings: { card_tap_events: "1" } });
  const button = parseRawButtonConfig(doc.buttons[1]);
  assert.notEqual(tapKey(rekeyTriggerCard(button).options), tapKey(button.options));
  for (const raw of Object.values(doc.subpages)) {
    const copy = rekeySubpageTriggers(raw);
    assert.equal(ids(copy).length, 1);
    assert.notEqual(ids(copy)[0], ids(raw)[0]);
  }
  const previous = key(doc.buttons[1]);
  doc.buttons[5] = doc.buttons[1].replace("Kitchen", "New");
  delete doc.buttons[1];
  assert.equal(key(prepareTapIds(doc).buttons[5]), previous);
  doc.buttons[6] = doc.buttons[5];
  assert.notEqual(key(prepareTapIds(doc).buttons[6]), previous);
});

test("exclude informational modes and bound storage growth on a full panel", () => {
  for (const type of ["sensor","weather","weather_forecast","wifi_qr","clock","image","presence","calendar"])
    assert.equal(interactiveCard({ type, entity: "sensor.test" }), false);
  assert.equal(interactiveCard({ type: "vacuum", sensor: "status" }), false);
  assert.equal(interactiveCard({ type: "media", sensor: "position" }), false);
  const buttons = Object.fromEntries(Array.from({ length: 32 }, (_, i) => [i+1, "switch.one;Kitchen"]));
  const doc = { deviceProfile: "test", settings: { card_tap_events: "1" }, buttons, subpages: {} };
  const prepared = prepareTapIds(doc);
  assert.equal(new Set(ids(prepared)).size, 32);
  assert.ok(encodePanelConfig(prepared).length - encodePanelConfig(doc).length <= 32 * 28);
});
