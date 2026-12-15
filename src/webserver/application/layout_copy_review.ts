import type { CardConfig } from "../contracts/types";
import type { NativePanelConfigController } from "../controllers/native_panel_config_controller";
import { inspectLayoutForGrid } from "../features/ai_layout_plan";
import type { BackupFileController } from "../features/backup_file_controller";
import { planPanelLayoutCopy, readLayoutCopyBackup } from "../model/panel_layout_copy";
import { PageTransferConflict } from "../model/page_card_transfer";
import { state } from "../state/app_instance";
import type { ApplicationDomServices, ApplicationLayoutState } from "./application_context";
import type { ApplicationApiFeature } from "./api";
import type { ControlsShellFeature } from "./controls_shell";
import type { EntityCatalogClient } from "./entity_catalog";
import type { GridFeature } from "./grid";

interface LayoutCopyOptions {
  dom: Pick<ApplicationDomServices, "document" | "window">;
  layout: ApplicationLayoutState;
  native: NativePanelConfigController;
  files: BackupFileController;
  catalog: EntityCatalogClient;
  shell: Pick<ControlsShellFeature, "isConfigLocked" | "syncConfigLockUi" | "showBanner">;
  api: Pick<ApplicationApiFeature, "postQueueIdle" | "postQueueHadError">;
  grid: Pick<GridFeature, "flushMainGridSave">;
  supports(card: CardConfig): boolean;
}

export function createLayoutCopyReview(options: LayoutCopyOptions): () => void {
  const { dom: { document, window }, layout, native } = options;
  let activeReview = false;
  const mayEdit = () => !options.shell.isConfigLocked() && !state.settingsDraft?.dirty && !state.settingsDraft?.isNew;
  const geometry = () => ({ slots: layout.numSlots, cells: layout.previewSlots, columns: layout.gridCols });
  const changed = "The destination layout changed. Open the backup again to review the latest layout.";
  return () => {
    if (activeReview) return;
    if (!mayEdit()) {
      options.shell.showBanner("Finish editing the open card or wait for the panel to reconnect before copying a layout.", "warning");
      return;
    }
    options.files.import((data) => { if (!activeReview) void review(data); });
  };

  async function review(data: unknown): Promise<void> {
    let source;
    try { source = readLayoutCopyBackup(data); }
    catch (error) {
      options.shell.showBanner(error instanceof Error ? error.message : "The backup could not be read.", "error");
      return;
    }
    activeReview = true;
    const controller = new AbortController();
    let applying = false;
    let reloadOnClose = false;
    const dialog = document.createElement("dialog");
    dialog.className = "layout-copy-review";
    dialog.setAttribute("aria-label", "Review layout copy");
    const heading = document.createElement("h2");
    heading.textContent = "Review layout copy";
    const description = document.createElement("p");
    description.textContent = "Applying replaces the cards and folders on this panel. Export a backup of this panel first if you need its current layout.";
    const detail = document.createElement("div");
    const status = document.createElement("p");
    status.setAttribute("role", "status");
    status.textContent = "Reading the destination layout…";
    const apply = document.createElement("button");
    apply.textContent = "Replace layout";
    apply.disabled = true;
    const close = document.createElement("button");
    close.textContent = "Close";
    close.autofocus = true;
    close.addEventListener("click", () => dialog.close());
    dialog.addEventListener("cancel", (event) => { if (applying) event.preventDefault(); });
    dialog.addEventListener("close", () => {
      controller.abort();
      dialog.remove();
      activeReview = false;
      if (reloadOnClose) window.location.reload();
    });
    dialog.append(heading, description, detail, status, apply, close);
    document.body.append(dialog);
    dialog.showModal();
    const listItems = (items: readonly string[]) => {
      const list = document.createElement("ul");
      for (const text of items) {
        const item = document.createElement("li");
        item.textContent = text;
        list.append(item);
      }
      return list;
    };

    try {
      options.grid.flushMainGridSave();
      await options.api.postQueueIdle();
      if (options.api.postQueueHadError()) throw new Error("A previous edit failed to save. Reload before copying a layout.");
      const available = await native.waitForDiscovery();
      if (available !== true) throw new Error("This panel needs firmware with native layout saving to copy a layout.");
      const previous = await native.saveQueue;
      if (previous !== "saved" && previous !== "mirror-failed") {
        throw new Error("A previous layout edit failed to save. Reload before copying a layout.");
      }
      const target = geometry();
      const revision = native.changeRevision();
      const before = await native.readSnapshot(controller.signal);
      if (!before) throw new Error("The destination layout could not be read.");
      const plan = planPanelLayoutCopy(source, before.document, {
        ...target, navigationDepth: native.writableNavigationDepth(),
        maxValueBytes: native.maxConfigValueBytes() ?? 2047, supports: options.supports,
      });
      const models = document.createElement("p");
      models.textContent = `${plan.sourceProfile} → ${plan.document.deviceProfile} · ${target.columns} columns, ${target.cells} cells per page`;
      detail.append(models);
      const existing = inspectLayoutForGrid(before.document, target.columns, target.cells);
      const current = document.createElement("details");
      const currentTitle = document.createElement("summary");
      currentTitle.textContent = "Current home screen";
      current.append(currentTitle, listItems(existing.cards.length
        ? existing.cards.map((card) => `${card.label} · cell ${card.position}`)
        : ["No cards are placed on the home screen."]));
      detail.append(current);
      for (const page of plan.pages) {
        const disclosure = document.createElement("details");
        disclosure.open = page.path === "Home";
        const title = document.createElement("summary");
        title.textContent = page.path === "Home" ? "Proposed home screen" : page.path;
        disclosure.append(title, listItems(page.cards));
        detail.append(disclosure);
      }
      if (plan.blocked.length) detail.append(listItems(plan.blocked));

      const unchecked = new Set(plan.references);
      const issues: string[] = [];
      const deadline = new AbortController();
      const timer = window.setTimeout(() => deadline.abort(), 35_000);
      controller.signal.addEventListener("abort", () => deadline.abort(), { once: true });
      try {
        for (const id of unchecked) {
          status.textContent = `Checking Home Assistant entities (${plan.references.length - unchecked.size + 1}/${plan.references.length})…`;
          const matches = await options.catalog.search(id, [id.split(".")[0]!], {
            includeHidden: true, includeDisabled: true, signal: deadline.signal,
          });
          const match = matches.find((record) => record.entity_id === id);
          if (!match || match.disabled || !match.available) {
            const reason = !match ? "not found in the destination catalogue" : match.disabled ? "disabled" : "currently unavailable";
            issues.push(`${id} · ${reason}`);
          }
          unchecked.delete(id);
        }
      } catch {
        // Earlier successful checks remain valid if Home Assistant disconnects mid-review.
      } finally {
        window.clearTimeout(timer);
      }
      if (controller.signal.aborted) return;
      if (issues.length || unchecked.size) {
        const entities = document.createElement("details");
        entities.open = true;
        const title = document.createElement("summary");
        title.textContent = "Home Assistant bindings to review";
        entities.append(title, listItems([...issues, ...[...unchecked].map((id) => `${id} · could not verify`)]));
        detail.append(entities);
      }
      status.textContent = plan.blocked.length ? "The layout has compatibility issues. Resolve them on the source and export it again."
        : "Review the new card positions and any Home Assistant binding warnings before applying.";
      apply.disabled = !!plan.blocked.length;
      apply.addEventListener("click", async () => {
        if (!mayEdit() || native.changeRevision() !== revision || JSON.stringify(geometry()) !== JSON.stringify(target)) {
          apply.disabled = true;
          status.textContent = changed;
          return;
        }
        apply.disabled = close.disabled = applying = true;
        state.nativeTransferActive = true;
        options.shell.syncConfigLockUi();
        status.textContent = "Checking for changes and saving the reviewed layout…";
        try {
          const result = await native.schedule((current, etag) => {
            if (etag !== before.etag || JSON.stringify(current) !== JSON.stringify(before.document)) {
              throw new PageTransferConflict(changed);
            }
            return plan.document;
          }, { retryConflicts: false });
          if (result === "conflict") status.textContent = changed;
          else if (result === "mirror-failed") {
            reloadOnClose = true;
            status.textContent = "Layout saved. The panel could not update its older-firmware copy.";
          } else if (result === "saved") {
            window.location.reload();
          } else {
            status.textContent = "The layout copy could not be confirmed. Reload the panel before retrying.";
          }
        } catch {
          status.textContent = "The layout copy could not be confirmed. Reload the panel before retrying.";
        } finally {
          state.nativeTransferActive = false;
          options.shell.syncConfigLockUi();
          close.disabled = applying = false;
        }
      }, { once: true });
    } catch (error) {
      if (!controller.signal.aborted) status.textContent = error instanceof Error ? error.message : "The layout could not be reviewed.";
    }
  }
}
