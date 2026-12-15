import { createNativeConfigBackupPayload } from "../../src/webserver/model/native_config_backup";
import { decodePanelPageDocument, encodePanelPageDocument } from "../../src/webserver/model/panel_config_conversion";
import { planPanelLayoutCopy, readLayoutCopyBackup } from "../../src/webserver/model/panel_layout_copy";
import type { PanelConfigDocument } from "../../src/webserver/model/panel_config";

function check(value: unknown, message: string): asserts value {
  if (!value) throw new Error(message);
}

export function runLayoutCopyTests() {
  const source = {
    deviceProfile: "big-panel",
    buttons: { 2: "light.table;Table", 11: ";Heating;;;;;subpage", 15: "sensor.humidity;Humidity" },
    subpages: { 11: "~B=Exit:12AB34,1|G,,Upstairs", 353: "~B,1|,sensor.hall,Hall" },
    settings: { button_order: "11,2w,15", button_on_color: "AABBCC", private_profile_setting: "A" },
  };
  const data = { format: "espcontrol.backup", version: 3, buttons: [],
    native_config: createNativeConfigBackupPayload(encodePanelPageDocument(source)) };
  const destination: PanelConfigDocument = {
    deviceProfile: "p4-4-inch", buttons: { 9: "light.old;Old" }, subpages: { 9: "B" },
    settings: { button_order: "9", button_on_color: "FF2244", private_profile_setting: "B" },
  };
  const target = { slots: 9, cells: 9, columns: 3, navigationDepth: 2, maxValueBytes: 4096, supports: () => true };
  const plan = planPanelLayoutCopy(readLayoutCopyBackup(data), destination, target);
  check(plan.blocked.length === 0, plan.blocked.join(" "));
  const out = decodePanelPageDocument(encodePanelPageDocument(plan.document));
  check(out.deviceProfile === destination.deviceProfile, "Writes the destination profile");
  check(out.buttons[1] === source.buttons[11], "Remaps the folder from source slot 11");
  check(out.buttons[2] === source.buttons[2], "Preserves the source card");
  check(out.buttons[9] === undefined && out.subpages[9] === undefined, "Replaces the destination cards and folders");
  check(out.settings.button_on_color === "FF2244" && out.settings.private_profile_setting === "B", "Keeps destination preferences");
  check(out.subpages[1] === source.subpages[11] && out.subpages[33] === source.subpages[353],
    "Remaps nested folders and preserves Back labels, colors and card data");
  check(plan.pages[2]?.path === "Home → Heating → Upstairs", "Shows the moved folder hierarchy");
  check(plan.pages[0]?.cards.includes("Table · cell 2 · 2 × 1"), "Previews the screen positions and dimensions");
  check(plan.references.join(",") === "light.table,sensor.hall,sensor.humidity", "Includes nested entity references");
  check(destination.buttons[9] === "light.old;Old", "Planning leaves the destination unchanged");

  const insufficient = planPanelLayoutCopy(source, destination, { ...target, cells: 4, columns: 1,
    navigationDepth: 1, supports: (card) => card.type !== "subpage", maxValueBytes: 8 });
  for (const pattern of [/nested folders/, /unsupported card type/, /does not fit/, /record size limit/]) {
    check(insufficient.blocked.some((issue) => pattern.test(issue)), `Missing compatibility feedback: ${pattern}`);
  }
  const nestedOverflow = { ...source, subpages: { ...source.subpages, 353: "~B,1,2|,sensor.hall,Hall|,sensor.extra,Extra" } };
  const full = planPanelLayoutCopy(nestedOverflow, destination, { ...target, cells: 2, columns: 2 });
  check(full.blocked.some((issue) => issue.includes("Upstairs → Extra") && issue.includes("does not fit")), "Counts the Back card in folder capacity");
}
