"use strict";
const test = require("node:test");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");

test("sensor card dual preview stack", () => {
  const { runSensorPreviewStackTests } = loadTypescriptTest("tests/web/sensor_preview_stack.test.ts");
  runSensorPreviewStackTests();
});
