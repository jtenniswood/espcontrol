import type { NativePanelConfigController } from "../controllers/native_panel_config_controller";
import { PageTransferConflict } from "../model/page_card_transfer";
import { aiLayoutAccessEnabled } from "../model/ai_layout_access";
import { cardSizeDefinition } from "../model/grid";
import { inspectLayoutForGrid, planLayoutForGrid, type LayoutChange } from "../features/ai_layout_plan";
import type { ApplicationContext } from "./application_context";

export async function reviewEspControlDraft(context: ApplicationContext, id: string): Promise<void> {
  const { document, window, fetch } = context.dom;
  const native: NativePanelConfigController = context.configuration.native;
  const dialog = document.createElement("dialog");
  const title = document.createElement("h2");
  title.textContent = "Review AI layout";
  const details = document.createElement("div");
  details.setAttribute("role", "status");
  details.textContent = "Loading the draft…";
  const apply = document.createElement("button");
  apply.textContent = "Apply layout";
  apply.disabled = true;
  const close = document.createElement("button");
  close.textContent = "Close";
  close.addEventListener("click", () => dialog.close());
  dialog.addEventListener("close", () => dialog.remove());
  dialog.append(title, details, apply, close);
  document.body.append(dialog);
  dialog.showModal();
  const url = new URL(window.location.href);
  url.searchParams.delete("espcontrol");
  window.history.replaceState(null, "", url);

  try {
    const fetchDraft = () => fetch("/api/v1/espcontrol/draft", {
      headers: { "X-EspControl-Draft": id }, cache: "no-store", credentials: "include",
    });
    const response = await fetchDraft();
    if (!response.ok) throw new Error("This draft expired or AI layout access was turned off. Ask for a new draft.");
    const draft = await response.json() as { generation: number; changes: LayoutChange[] };
    const snapshot = await native.readSnapshot();
    if (!snapshot || !aiLayoutAccessEnabled(snapshot.document) ||
        !/^"(?:v2-)?\d+"$/.test(snapshot.etag) ||
        Number(snapshot.etag.replace(/^"(?:v2-)?|"$/g, "")) !== draft.generation) {
      throw new Error("The saved layout changed. Ask for a new draft.");
    }
    const { config, totalSlots } = context.layout;
    const rotation = snapshot.document.settings.screen_rotation;
    const portrait = context.core.isPortraitRotation(rotation) ? config.portrait : undefined;
    const gridCols = portrait?.cols ?? config.cols;
    const cells = portrait?.slots ?? totalSlots;
    const proposed = planLayoutForGrid(snapshot.document, draft.changes, gridCols, cells);
    const current = inspectLayoutForGrid(snapshot.document, gridCols, cells).cards;
    const changed = inspectLayoutForGrid(proposed, gridCols, cells).cards;
    const list = document.createElement("ul");
    for (const after of changed) {
      const before = current.find(card => card.slot === after.slot)!;
      if (before.position === after.position && before.size === after.size) continue;
      const item = document.createElement("li");
      const size = cardSizeDefinition(after.size);
      item.textContent = `${after.label}: cell ${before.position} → ${after.position}, ${size.colSpan} × ${size.rowSpan}`;
      list.append(item);
    }
    if (!list.childElementCount) throw new Error("The draft has no changes.");
    details.replaceChildren(list);
    apply.disabled = false;
    apply.addEventListener("click", async () => {
      apply.disabled = true;
      try {
        const approved = await fetchDraft();
        if (!approved.ok || (await native.readSnapshot())?.etag !== snapshot.etag)
          throw new PageTransferConflict("The draft expired or the layout changed after review.");
        const result = await native.schedule(current => {
          if (!aiLayoutAccessEnabled(current) || JSON.stringify(current) !== JSON.stringify(snapshot.document))
            throw new PageTransferConflict("The layout changed after review.");
          return proposed;
        });
        if (result === "saved" || result === "mirror-failed") {
          details.textContent = "Layout saved. Reloading the editor…";
          const latest = new URL(window.location.href);
          latest.searchParams.delete("espcontrol");
          window.location.replace(latest);
        } else {
          details.textContent = "The layout could not be saved. Make sure AI layout access is enabled and request a new draft.";
        }
      } catch {
        details.textContent = "The layout could not be saved. Ask for a new draft.";
      }
    }, { once: true });
  } catch (error) {
    details.textContent = error instanceof Error ? error.message : "Could not review this draft.";
  }
}
