const test = require("node:test");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");

test("a binding repair preserves neighbouring data and targets exactly one saved field", () => {
  loadTypescriptTest("tests/web/binding_repair.test.ts").runBindingRepairTests();
});
