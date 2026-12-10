const test = require("node:test");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");

test("layout copy previews nested remapping, settings isolation and destination restrictions", () => {
  loadTypescriptTest("tests/web/panel_layout_copy.test.ts").runLayoutCopyTests();
});
