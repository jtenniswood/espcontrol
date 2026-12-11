import type { CardConfig } from "../contracts/types";
import type { NativePanelConfigController } from "../controllers/native_panel_config_controller";
import { cloneCardConfig } from "../model/card";
import type { HomeAssistantEntityRecord } from "../model/entity_catalog";
import { PageTransferConflict } from "../model/page_card_transfer";
import { planRoomLayout, ROOM_CARD_TYPES, suggestRoomCards } from "../model/room_layout";
import { state } from "../state/app_instance";
import type { ApplicationDomServices, ApplicationLayoutState } from "./application_context";
import type { ApplicationApiFeature } from "./api";
import type { ControlsShellFeature } from "./controls_shell";
import type { EntityCatalogClient } from "./entity_catalog";
import type { GridFeature } from "./grid";

interface RoomLayoutOptions {
  dom: Pick<ApplicationDomServices, "document" | "window">;
  layout: ApplicationLayoutState;
  native: NativePanelConfigController;
  catalog: Pick<EntityCatalogClient, "areaPage" | "panelRoom" | "searchPage">;
  shell: Pick<ControlsShellFeature, "isConfigLocked" | "syncConfigLockUi" | "showBanner">;
  api: Pick<ApplicationApiFeature, "postQueueIdle" | "postQueueHadError">;
  grid: Pick<GridFeature, "flushMainGridSave">;
  prepare(card: CardConfig, inFolder: boolean): CardConfig | null;
}

const MAX_SUGGESTIONS = 6;
const changed = "Home changed while you were reviewing. Close this preview and choose an empty cell again.";

export function createRoomLayoutReview(options: RoomLayoutOptions): (homeCell: number) => void {
  const { dom: { document, window }, native, layout, catalog, shell } = options;
  const mayEdit = () => !shell.isConfigLocked() && !state.settingsDraft?.dirty && !state.settingsDraft?.isNew;
  const geometry = () => ({ slots: layout.previewSlots, columns: layout.gridCols });
  let opened = false;

  return (homeCell) => {
    if (opened) return;
    if (!mayEdit()) {
      shell.showBanner("Finish editing the open card or wait for the panel to reconnect before adding a room folder.", "warning");
      return;
    }
    void review(homeCell);
  };

  async function review(homeCell: number): Promise<void> {
    opened = true;
    const controller = new AbortController();
    const { signal } = controller;
    let saving = false;
    let reloadOnClose = false;
    let applyPlan: (() => Promise<void>) | undefined;
    let nextAreaPage: number | null = 0;

    const dialog = document.createElement("dialog");
    dialog.className = "layout-copy-review room-layout-review";
    dialog.setAttribute("aria-label", "Suggest room layout");
    const heading = document.createElement("h2");
    heading.textContent = "Suggest room layout";
    const description = document.createElement("p");
    description.textContent = "Add a folder to Home with cards from a Home Assistant area.";
    const areaLabel = document.createElement("label");
    areaLabel.textContent = "Home Assistant area ";
    areaLabel.htmlFor = "room-layout-area";
    const areaSelect = document.createElement("select");
    areaSelect.id = "room-layout-area";
    areaSelect.add(new Option("Choose an area", ""));
    areaSelect.disabled = true;
    const manualArea = document.createElement("input");
    manualArea.id = "room-layout-area-name";
    manualArea.hidden = true;
    manualArea.disabled = true;
    areaLabel.append(areaSelect, manualArea);

    const button = (label: string) => {
      const control = document.createElement("button");
      control.type = "button";
      control.textContent = label;
      return control;
    };
    const more = button("More areas");
    more.hidden = true;
    const preview = button("Preview cards");
    const apply = button("Add room folder");
    preview.disabled = apply.disabled = true;
    const close = button("Close");
    close.autofocus = true;
    const detail = document.createElement("div");
    const status = document.createElement("p");
    status.setAttribute("role", "status");
    status.textContent = "Reading Home Assistant areas…";

    close.addEventListener("click", () => dialog.close());
    dialog.addEventListener("cancel", (event) => { if (saving) event.preventDefault(); });
    dialog.addEventListener("close", () => {
      controller.abort();
      dialog.remove();
      opened = false;
      if (reloadOnClose) window.location.reload();
    });
    dialog.append(heading, description, areaLabel, more, preview, detail, status, apply, close);
    document.body.append(dialog);
    dialog.showModal();

    const selectedArea = () => areaSelect.hidden ? manualArea.value.trim() : areaSelect.value;
    function resetPreview(): void {
      applyPlan = undefined;
      detail.replaceChildren();
      status.textContent = "";
      apply.disabled = true;
      preview.disabled = !selectedArea() || new TextEncoder().encode(selectedArea()).length > 120;
    }
    areaSelect.addEventListener("change", resetPreview);
    manualArea.addEventListener("input", resetPreview);
    more.addEventListener("click", () => void loadAreas());
    preview.addEventListener("click", () => void previewCards());
    apply.addEventListener("click", () => void applyPlan?.());

    async function loadAreas(): Promise<void> {
      if (nextAreaPage === null) return;
      more.disabled = preview.disabled = apply.disabled = true;
      try {
        const cursor = nextAreaPage;
        const page = await catalog.areaPage(cursor, signal);
        if (signal.aborted) return;
        if (!page && cursor === 0) {
          areaSelect.hidden = true;
          manualArea.hidden = manualArea.disabled = false;
          areaLabel.htmlFor = manualArea.id;
          nextAreaPage = null;
          status.textContent = "Enter the exact Home Assistant area name, or update the integration to choose from a list.";
          return;
        }
        if (!page) throw new Error("Home Assistant did not return the next page of areas.");
        const loaded = new Set(Array.from(areaSelect.options, item => item.value));
        for (const area of page.areas) if (!loaded.has(area)) {
          areaSelect.add(new Option(area, area));
          loaded.add(area);
        }
        nextAreaPage = page.nextCursor;
        if (cursor === 0) {
          const room = await catalog.panelRoom();
          if (signal.aborted) return;
          if (room) {
            if (!loaded.has(room)) areaSelect.add(new Option(room, room));
            areaSelect.value = room;
          }
        }
        areaSelect.disabled = areaSelect.options.length <= 1;
        preview.disabled = !selectedArea();
        apply.disabled = !applyPlan;
        status.textContent = areaSelect.disabled ? "Create an area in Home Assistant, then reopen this preview." : "";
      } catch {
        if (!signal.aborted) {
          preview.disabled = !selectedArea();
          apply.disabled = !applyPlan;
          status.textContent = "Could not read areas from Home Assistant. Check the connection and try again.";
        }
      } finally {
        more.hidden = nextAreaPage === null;
        more.disabled = false;
        more.textContent = nextAreaPage === 0 ? "Retry areas" : "More areas";
      }
    }

    async function previewCards(): Promise<void> {
      const area = selectedArea();
      resetPreview();
      preview.disabled = areaSelect.disabled = manualArea.disabled = more.disabled = true;
      status.textContent = "Looking for room cards…";
      try {
        if (!options.prepare(cloneCardConfig({ type: "subpage" }), false)) throw new Error("This panel does not support folders.");
        options.grid.flushMainGridSave();
        await options.api.postQueueIdle();
        signal.throwIfAborted();
        if (options.api.postQueueHadError() || !mayEdit()) throw new Error("Finish saving the panel before previewing room cards.");
        if (await native.waitForDiscovery() !== true) throw new Error("This panel needs firmware with native layout saving.");
        const previous = await native.saveQueue;
        if (previous !== "saved" && previous !== "mirror-failed") throw new Error("A previous layout edit failed to save. Reload before adding a room folder.");
        const target = geometry();
        const revision = native.changeRevision();
        const snapshot = await native.readSnapshot(signal);
        if (!snapshot) throw new Error("This panel needs firmware with native layout saving.");
        const { document: config, etag: version } = snapshot;
        const records: HomeAssistantEntityRecord[] = [];
        for (const domain of Object.keys(ROOM_CARD_TYPES)) {
          signal.throwIfAborted();
          const page = await catalog.searchPage("", [domain], { area, signal });
          records.push(...page.entities);
        }
        if (signal.aborted) return;
        const cards = suggestRoomCards(area, records, Math.min(MAX_SUGGESTIONS, target.slots - 1),
          card => options.prepare(card, true));
        if (!cards.length) {
          status.textContent = "No compatible lights, thermostats, fans, or sensors were available in this area.";
          return;
        }

        const choices = document.createElement("fieldset");
        const legend = document.createElement("legend");
        legend.textContent = "Cards in the new room folder";
        choices.append(legend);
        const selections = cards.map(card => {
          const label = document.createElement("label");
          const checkbox = document.createElement("input");
          checkbox.type = "checkbox";
          checkbox.checked = true;
          checkbox.addEventListener("change", buildPlan);
          label.append(checkbox, " ", card.label, " · ", card.entity);
          choices.append(label);
          return { checkbox, card };
        });
        detail.append(choices);
        buildPlan();

        function buildPlan(): void {
          const selected = selections.filter(({ checkbox }) => checkbox.checked).map(({ card }) => card);
          applyPlan = undefined;
          apply.disabled = true;
          if (!selected.length) {
            status.textContent = "Select at least one card.";
            return;
          }
          try {
            const proposed = planRoomLayout(config, target, homeCell, area, selected, native.maxConfigValueBytes() ?? 2047);
            status.textContent = `Selected cards: ${selected.length}`;
            applyPlan = async () => {
              if (!mayEdit() || native.changeRevision() !== revision || JSON.stringify(geometry()) !== JSON.stringify(target)) {
                apply.disabled = true;
                status.textContent = changed;
                return;
              }
              apply.disabled = close.disabled = preview.disabled = more.disabled = true;
              areaSelect.disabled = manualArea.disabled = choices.disabled = saving = true;
              state.nativeTransferActive = true;
              shell.syncConfigLockUi();
              status.textContent = "Saving the room folder…";
              try {
                const result = await native.schedule((current, etag) => {
                  if (etag !== version || JSON.stringify(current) !== JSON.stringify(config)) {
                    throw new PageTransferConflict(changed);
                  }
                  return proposed;
                }, { retryConflicts: false });
                if (result === "saved") window.location.reload();
                else if (result === "mirror-failed") {
                  reloadOnClose = true;
                  status.textContent = "Room folder saved. The panel could not update its older-firmware copy.";
                } else if (result === "conflict") status.textContent = changed;
                else status.textContent = "The save could not be confirmed. Reload the panel before retrying.";
              } catch {
                status.textContent = "The save could not be confirmed. Reload the panel before retrying.";
              } finally {
                state.nativeTransferActive = false;
                shell.syncConfigLockUi();
                close.disabled = saving = false;
              }
            };
            apply.disabled = false;
          } catch (error) {
            status.textContent = error instanceof Error ? error.message : "This room folder does not fit.";
          }
        }
      } catch (error) {
        if (!signal.aborted) status.textContent = error instanceof Error ? error.message : "Could not preview cards.";
      } finally {
        more.disabled = preview.disabled = false;
        areaSelect.disabled = Boolean(areaSelect.hidden);
        manualArea.disabled = Boolean(manualArea.hidden);
      }
    }

    await loadAreas();
  }
}
