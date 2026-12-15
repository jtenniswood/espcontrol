"use strict";

const assert = require("node:assert/strict");
const { test } = require("node:test");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");
const {
  additionalSupportingMode, additionalSupportingModes, additionalSupportingSample,
  preserveAdditionalSupportingInformation, withSupportingMode,
} = loadTypescriptTest("src/webserver/application/card_supporting_information.ts");

test("preview reads the selected mode once and skips cards without a supporting line", () => {
  let reads = 0;
  const options = { toString() { reads++; return "supporting_information=reading"; } };
  const sensor = { type: "sensor", options, unit: "W" };
  assert.equal(additionalSupportingSample(sensor, additionalSupportingMode(sensor)), "42 W");
  assert.equal(reads, 1);
  const clock = { type: "clock", options };
  assert.equal(additionalSupportingSample(clock, additionalSupportingMode(clock)), "");
  assert.equal(reads, 1);
});

test("changing the source keeps the dropdown while its choices stay the same", () => {
  const card = { type: "", sensor: "sensor.plug" };
  const choices = additionalSupportingModes(card);
  assert.deepEqual(choices, ["off", "reading"]);
  card.sensor = "sensor.power";
  assert.equal(additionalSupportingModes(card), choices);
  card.sensor = "";
  assert.deepEqual(additionalSupportingModes(card), []);
});

test("default and incompatible modes are omitted without losing unrelated options", () => {
  for (const [type, sensor, defaultMode] of [
    ["fan_direction", "", "title"], ["slider", "", "show"], ["vacuum", "status", "status"],
    ["vacuum", "dock", "off"], ["media", "playlist", "off"],
  ]) {
    const card = { type, sensor, options: "card_on_color=ABCDEF" };
    const modes = additionalSupportingModes(card);
    assert.equal(additionalSupportingMode(card), defaultMode);
    const other = modes[1];
    const saved = withSupportingMode(card.options, modes, other);
    assert.equal(saved, "supporting_information=" + other + "," + card.options);
    assert.equal(withSupportingMode(saved, modes, defaultMode), card.options);
    assert.equal(withSupportingMode(saved, modes, "unknown"), card.options);
  }
});

test("changing a robot sublabel preserves the validated battery sensor", () => {
  const robot = { type: "vacuum", sensor: "status" };
  const source = "supporting_information=battery,battery_entity=sensor.robot_battery";
  const saved = preserveAdditionalSupportingInformation(robot, source);
  assert.equal(saved, source);
  assert.equal(withSupportingMode(saved, additionalSupportingModes(robot), "status"), "battery_entity=sensor.robot_battery");
  assert.equal(preserveAdditionalSupportingInformation(robot, source.replace("sensor.", "light.")), "supporting_information=battery");
});
