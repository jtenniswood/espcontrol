import manifest from "../../devices/manifest.json";
import { CARD_SIZE_DEFINITIONS } from "../../src/webserver/model/grid";
import type { PanelConfigDocument } from "../../src/webserver/model/panel_config";
import { inspectLayoutForGrid, planLayoutForGrid, type LayoutChange } from "../../src/webserver/features/ai_layout_plan";

interface Profile {
  slots: number;
  layout: { cols: number };
  rotation?: { enabled: boolean; default?: string };
  web: { screen: { aspect: string }; portrait?: { cols: number; slots?: number } };
}

const profiles: Record<string, Profile> = manifest.devices;

function dimensions(document: PanelConfigDocument) {
  const profile = profiles[document.deviceProfile];
  if (!profile) throw new Error("This display profile is unavailable in this version of the connector.");
  const rotation = document.settings.screen_rotation || profile.rotation?.default;
  const portrait = (rotation === "90" || rotation === "270") ? profile.web.portrait : undefined;
  const columns = portrait?.cols ?? profile.layout.cols;
  const cells = portrait?.slots ?? profile.slots;
  return { columns, cells };
}

export function inspectLayout(document: PanelConfigDocument) {
  const { columns, cells } = dimensions(document);
  return inspectLayoutForGrid(document, columns, cells);
}

export function planLayout(document: PanelConfigDocument, changes: LayoutChange[]) {
  const { columns, cells } = dimensions(document);
  return planLayoutForGrid(document, changes, columns, cells);
}

export function layoutForReview(document: PanelConfigDocument) {
  const { columns, cells, cards } = inspectLayout(document);
  return { columns, cells, cards, sizes: CARD_SIZE_DEFINITIONS.slice(0, 7).map(({ size, rowSpan, colSpan }) =>
    ({ size, rows: rowSpan, columns: colSpan })) };
}
