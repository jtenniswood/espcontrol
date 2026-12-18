"use strict";
const test = require("node:test");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");

test("sensor card second entity option", () => {
  const { runSensorSecondaryEntityTests } = loadTypescriptTest("tests/web/sensor_secondary_entity.test.ts");
  runSensorSecondaryEntityTests();
});

test("sensor card second reading unit and precision", () => {
  const { runSensorSecondaryReadingOptionTests } = loadTypescriptTest("tests/web/sensor_secondary_entity.test.ts");
  runSensorSecondaryReadingOptionTests();
});
