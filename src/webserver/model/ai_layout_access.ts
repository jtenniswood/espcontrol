import type { PanelConfigDocument } from "./panel_config";

export const AI_LAYOUT_ACCESS_SETTING = "ai_layout_access";

export function aiLayoutAccessEnabled(document: PanelConfigDocument): boolean {
  return document.settings[AI_LAYOUT_ACCESS_SETTING] === "1";
}
