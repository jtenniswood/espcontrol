const test = require("node:test");
const fs = require("node:fs");
const path = require("node:path");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");

const ROOT = path.resolve(__dirname, "../../..");
const migrationFixture = JSON.parse(fs.readFileSync(
  path.join(ROOT, "compatibility", "fixtures", "panel_config_migration_v1.json"),
  "utf8",
));

test("native PanelConfig migration client", async () => {
  const { runNativePanelConfigTests } = loadTypescriptTest("tests/web/native_panel_config.test.ts");
  await runNativePanelConfigTests(migrationFixture);
});

test("native backup snapshots preserve records and serialize with saves", async () => {
  await loadTypescriptTest("tests/web/native_panel_config.test.ts").runNativePanelConfigBackupTests();
});

test("calendar editor requires explicit firmware support", async () => {
  await loadTypescriptTest("tests/web/native_panel_config.test.ts").runFamilyCalendarCapabilityTests();
});

test("native readiness errors cannot select legacy saves", async () => {
  await loadTypescriptTest("tests/web/native_panel_config.test.ts").runNativeReadinessTests();
});

test("editor negotiates document v2 and bounds v1 fallback", async () => {
  await loadTypescriptTest("tests/web/native_panel_config_versions.test.ts").runNativePanelConfigVersionTests();
});

test("negotiated editing preserves compatible backups and future graphs", async () => {
  await loadTypescriptTest("tests/web/native_panel_config_versions.test.ts").runNativeNegotiatedBackupTests();
});

test("nested snapshots and saves require explicit reader and writer depth capabilities", async () => {
  await loadTypescriptTest("tests/web/native_panel_config_versions.test.ts").runNativeNestedPageClientTests();
});

test("disconnect cancels an active snapshot and releases queued refreshes and saves", { timeout: 5000 }, async () => {
  await loadTypescriptTest("tests/web/native_panel_config_versions.test.ts").runNativeSnapshotCancellationTests();
});
