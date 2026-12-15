const test = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");
const { loadTypeScriptModule } = require("../../../scripts/load_typescript_module");

const load = name => loadTypeScriptModule(path.resolve(__dirname, "../../../src/webserver/model", name));
const { suggestRoomCards, planRoomLayout } = load("room_layout.ts");
const { parseRawButtonConfig } = load("card.ts");
const { parseRawSubpageConfig } = load("subpage.ts");
const { cardContractSubpageTypeFromCode } = load("../generated/card_contract.ts");

const entity = (entity_id, overrides = {}) => ({
  entity_id, domain: entity_id.split(".")[0], name: entity_id, area_name: "Kitchen",
  available: true, ...overrides,
});

test("suggestions diversify compatible, available entities and exclude other areas and unsafe domains", () => {
  const cards = suggestRoomCards("Kitchen", [
    entity("light.a"), entity("light.b"), entity("light.a"),
    entity("light.other", { area_name: "Hall" }), entity("sensor.temp"),
    entity("sensor.disabled", { disabled: true }), entity("sensor.unavailable", { available: false }),
    entity("sensor.hidden", { hidden: true }), entity("climate.room"), entity("fan.panel_unsupported"),
    entity("lock.front"), entity("cover.garage"),
  ], 6, card => card.type === "fan_control" ? null : card);
  assert.deepEqual(Array.from(cards, ({ entity }) => entity), ["light.a", "climate.room", "sensor.temp", "light.b"]);
});

test("room folder uses its reviewed cell and preserves existing and dormant config records", () => {
  const layout = { slots: 9, columns: 3 };
  const original = { deviceProfile: "panel", buttons: { 1: "light.old;Old", 4: ";Hidden;;;;;subpage" },
    settings: { button_order: "1", kept: "setting" }, subpages: { 1: "B|", 4: "B,1|light.dormant:Dormant" } };
  const initial = JSON.stringify(original);
  const cards = suggestRoomCards("Kitchen", [entity("light.island"), entity("sensor.air")], 6, card => card);
  const proposed = planRoomLayout(original, layout, 2, "Kitchen", cards, 2047);
  assert.equal(JSON.stringify(original), initial);
  assert.equal(proposed.buttons[1], original.buttons[1]);
  assert.equal(proposed.buttons[4], original.buttons[4]);
  assert.equal(proposed.subpages[4], original.subpages[4]);
  assert.equal(proposed.settings.kept, original.settings.kept);
  assert.equal(proposed.settings.button_order, "1,,2");
  assert.equal(parseRawButtonConfig(proposed.buttons[2]).label, "Kitchen");
  const folder = parseRawSubpageConfig(proposed.subpages[2], cardContractSubpageTypeFromCode);
  assert.equal(folder.backLabel, "Back");
  assert.deepEqual(Array.from(folder.buttons.filter(card => card.entity), card => card.entity), ["light.island", "sensor.air"]);
  assert.throws(() => planRoomLayout(original, layout, 0, "Kitchen", cards, 2047), /no longer empty/);
  assert.throws(() => planRoomLayout(original, layout, 2, "Kitchen", cards, 30), /storage limit/);
});
