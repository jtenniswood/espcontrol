import { createReorderableToggleRow, createTypePickerOption } from "./ui_primitives";
import { state } from "../state/app_instance";
import { CLOCK_BAR_CATALOG, CLOCK_BAR_DATE_PARTS, CLOCK_BAR_MAX_ITEMS, DEFAULT_CLOCK_BAR_DATE_PARTS,
  createClockBarElement, isClockBarSensor,
  type ClockBarDatePart, type ClockBarElement, type ClockBarGroup, type ClockBarType } from "../model/clock_bar";
import type { ClockBarFeature } from "./clock_bar_state";
import type { UiRuntimeState } from "./state";
import type { ControlsFieldsFeature } from "./controls_fields";
import type { ControlsShellFeature } from "./controls_shell";

const clockBarTypeIcons: Record<ClockBarType, string> = {
  temperature: "thermometer",
  humidity: "water-percent",
  battery: "battery-medium",
  power: "lightning-bolt",
  energy: "meter-electric",
  illuminance: "weather-sunny",
  pressure: "gauge",
  co2: "leaf",
  weather: "weather-partly-cloudy",
  time: "clock-outline",
  date: "calendar-month",
  network: "cog",
  night: "weather-night",
  device_battery: "battery",
};

export function createClockBarEditor(runtime: UiRuntimeState, clockBar: ClockBarFeature, dependencies: {
  entityInput(id: string, value: string, placeholder: string, domains: string[]): HTMLInputElement;
  entityValue(input: HTMLInputElement): string;
  fields: Pick<ControlsFieldsFeature, "selectField" | "fieldWithControl" | "textInput">;
  createActionButton: ControlsShellFeature["createActionButton"];
  locked(): boolean;
  close(): void;
}) {
  const els = runtime.els;
  function showPanel(heading: string, picker = false) {
    const container = els.buttonSettings as HTMLElement;
    container.replaceChildren();
    els.settingsOverlay?.classList.add("sp-visible");
    els.settingsOverlay?.querySelector(".sp-settings-modal")?.classList.toggle("sp-card-chooser-open", picker);
    const title = document.createElement("div");
    title.className = "sp-section-title";
    title.textContent = heading;
    container.appendChild(title);
    const panel = document.createElement("div"); panel.className = "sp-panel"; container.appendChild(panel);
    return panel;
  }
  function open(id?: string, group: ClockBarGroup = "left") {
    if (dependencies.locked() || !state.clockBarLayoutSupported || state.clockBarLayoutSaving) return;
    if (id === undefined) {
      showTypePicker(group);
      return;
    }
    const selected = clockBar.layout().items.find(item => item.id === id);
    if (selected) showForm({ ...selected }, true);
  }
  function showTypePicker(group: ClockBarGroup) {
    const panel = showPanel("Add clock bar element", true);
    const list = document.createElement("div");
    list.id = "sp-clockbar-type-picker";
    list.className = "sp-card-type-list";
    list.setAttribute("role", "group");
    list.setAttribute("aria-label", "Clock Bar element type");
    const types = clockBar.availableTypes().sort((a, b) =>
      CLOCK_BAR_CATALOG[a].label.localeCompare(CLOCK_BAR_CATALOG[b].label, "en"));
    for (const type of types) {
      const label = CLOCK_BAR_CATALOG[type].label;
      const option = createTypePickerOption({ label, icon: clockBarTypeIcons[type] });
      option.addEventListener("click", () => {
        if (!dependencies.locked() && !state.clockBarLayoutSaving) {
          showForm(createClockBarElement(type, group, clockBar.layout().items), false);
        }
      });
      list.appendChild(option);
    }
    panel.appendChild(list);
    list.querySelector("button")?.focus();
  }
  function dateDetails(initial: readonly ClockBarDatePart[]) {
    const field = document.createElement("fieldset");
    field.className = "sp-field sp-clockbar-date-details";
    const legend = document.createElement("legend");
    legend.className = "sp-field-label";
    legend.textContent = "Date details";
    const list = document.createElement("div");
    list.className = "sp-light-tab-list";
    field.append(legend, list);

    const labels = { day: "Day", month: "Month", year: "Year", weekday: "Weekday" };
    const supported = CLOCK_BAR_DATE_PARTS.filter(part => part !== "weekday" || clockBar.supportsDateWeekday());
    const order = [...initial, ...supported.filter(part => !initial.includes(part))];
    const rows = order.map(part => {
      const controls = createReorderableToggleRow(document, {
        id: "sp-clockbar-date-" + part, label: labels[part], checked: initial.includes(part),
      });
      controls.row.draggable = false;
      controls.drag.draggable = true;
      list.appendChild(controls.row);
      return { part, ...controls };
    });

    const canReorder = () => !dependencies.locked() && !state.clockBarLayoutSaving;
    function updateButtons() {
      for (const { row, moveUp, moveDown } of rows) {
        moveUp.disabled = !row.previousElementSibling;
        moveDown.disabled = !row.nextElementSibling;
      }
    }
    for (const { row, moveUp, moveDown } of rows) {
      const move = (up: boolean) => {
        const sibling = up ? row.previousElementSibling : row.nextElementSibling;
        if (!sibling || !canReorder()) return;
        list.insertBefore(row, up ? sibling : sibling.nextElementSibling);
        updateButtons();
        const button = up ? moveUp : moveDown;
        (button.disabled ? (up ? moveDown : moveUp) : button).focus();
      };
      moveUp.addEventListener("click", () => move(true));
      moveDown.addEventListener("click", () => move(false));
    }

    let drag: { row: HTMLElement; originalNext: Element | null; pointerId: number | undefined } | undefined;
    function closestRow(target: EventTarget | null) {
      const row = target instanceof Element ? target.closest<HTMLElement>(".sp-light-tab-row") : null;
      return row?.parentElement === list ? row : null;
    }
    function startDrag(row: HTMLElement, pointerId?: number) {
      drag = { row, originalNext: row.nextElementSibling, pointerId };
      row.classList.add("sp-dragging");
    }
    function dragOver(row: HTMLElement | null, clientY: number) {
      if (!drag || !row || row === drag.row) return;
      const rect = row.getBoundingClientRect();
      const before = clientY < rect.top + rect.height / 2 ? row : row.nextElementSibling;
      if (before !== drag.row) list.insertBefore(drag.row, before);
    }
    function finishDrag(keepOrder: boolean) {
      if (!drag) return;
      if (!keepOrder || !canReorder()) list.insertBefore(drag.row, drag.originalNext);
      drag.row.classList.remove("sp-dragging");
      drag = undefined;
      updateButtons();
    }

    list.addEventListener("dragstart", event => {
      const row = closestRow(event.target);
      if (!row || !canReorder() || !event.dataTransfer) { event.preventDefault(); return; }
      startDrag(row);
      event.dataTransfer.effectAllowed = "move";
      event.dataTransfer.setData("text/plain", row.textContent ?? "");
    });
    list.addEventListener("dragover", event => {
      if (!drag) return;
      event.preventDefault();
      dragOver(closestRow(event.target), event.clientY);
    });
    list.addEventListener("drop", event => {
      if (!drag) return;
      event.preventDefault();
      finishDrag(true);
    });
    list.addEventListener("dragend", () => finishDrag(false));

    list.addEventListener("pointerdown", event => {
      if (/^mouse$/.test(event.pointerType) || !event.isPrimary || !canReorder() || drag ||
          !(event.target instanceof Element) || !event.target.closest(".sp-light-tab-drag")) return;
      const row = closestRow(event.target);
      if (!row) return;
      event.preventDefault();
      list.setPointerCapture(event.pointerId);
      startDrag(row, event.pointerId);
    });
    list.addEventListener("pointermove", event => {
      if (!drag || drag.pointerId !== event.pointerId) return;
      dragOver(closestRow(document.elementFromPoint(event.clientX, event.clientY)), event.clientY);
    });
    list.addEventListener("pointerup", event => {
      if (!drag || drag.pointerId !== event.pointerId) return;
      finishDrag(list.contains(document.elementFromPoint(event.clientX, event.clientY)));
    });
    list.addEventListener("lostpointercapture", event => {
      if (drag?.pointerId === event.pointerId) finishDrag(false);
    });

    updateButtons();
    return {
      field,
      value: () => Array.from(list.children).flatMap(row => {
        const detail = rows.find(detail => detail.row === row);
        return detail?.input.checked ? [detail.part] : [];
      }),
    };
  }

  function showForm(draft: ClockBarElement, editing: boolean) {
    const panel = showPanel(CLOCK_BAR_CATALOG[draft.type].label);
    const sensor = isClockBarSensor(draft.type);
    const weather = draft.type === "weather";
    const displaysNumber = sensor && draft.type !== "battery";
    const error = document.createElement("p"); error.className = "sp-banner sp-error"; error.hidden = true;
    error.setAttribute("role", "alert");
    const showError = (message: string) => { error.textContent = message; error.hidden = false; };
    const { selectField, fieldWithControl, textInput } = dependencies.fields;
    const entity = dependencies.entityInput("sp-clockbar-entity", draft.entity,
      weather ? "weather.home" : "sensor.room_temperature", [weather ? "weather" : "sensor"]);
    entity.maxLength = 120;
    const entityField = fieldWithControl(weather ? "Home Assistant weather entity" : "Home Assistant sensor", entity.id, entity);
    const unit = textInput("sp-clockbar-unit", draft.unit, "e.g. °C");
    unit.maxLength = 12;
    const unitField = fieldWithControl("Unit", unit.id, unit);
    const precision = selectField("Unit Precision", "sp-clockbar-precision",
      [["0", "10"], ["1", "10.2"]], String(Math.min(draft.precision, 1)));
    const prominence = selectField("Prominence", "sp-clockbar-prominence",
      [["normal", "Normal"], ["subtle", "Subtle"]], draft.prominence ?? "normal");
    entityField.hidden = !sensor && !weather;
    unitField.hidden = !displaysNumber;
    precision.field.hidden = !displaysNumber;
    panel.append(entityField, unitField, precision.field);
    const date = draft.type === "date" && clockBar.supportsDateParts()
      ? dateDetails(draft.dateParts ?? DEFAULT_CLOCK_BAR_DATE_PARTS)
      : undefined;
    if (date) panel.append(date.field);
    panel.append(prominence.field, error);

    const actions = document.createElement("div");
    actions.className = "sp-btn-row sp-btn-row--save";
    const rightGroup = document.createElement("div");
    rightGroup.className = "sp-btn-group-right";
    panel.appendChild(actions);
    function button(label: string, style: string, handler: () => Promise<void>, icon?: string) {
      const button = dependencies.createActionButton("sp-action-btn " + style, icon ? "" : label, icon, label) as HTMLButtonElement;
      button.title = label;
      button.addEventListener("click", () => { if (!dependencies.locked() && !state.clockBarLayoutSaving) void handler(); });
      return button;
    }
    if (editing) {
      actions.classList.add("sp-has-delete");
      actions.appendChild(button("Delete", "sp-delete-btn", async () => { if (await remove([draft.id])) dependencies.close(); }, "trash-can-outline"));
    } else {
      actions.classList.add("sp-has-secondary");
      const back = dependencies.createActionButton("sp-action-btn sp-cancel-btn", "Back");
      back.addEventListener("click", () => open(undefined, draft.group));
      actions.appendChild(back);
    }
    const save = button(editing ? "Save" : "Add element", "sp-save-btn", async () => {
      const current = clockBar.layout();
      if (!editing && current.items.length >= CLOCK_BAR_MAX_ITEMS) { showError("A clock bar supports up to 12 elements."); return; }
      const sensorEntity = dependencies.entityValue(entity).trim();
      // Retain a saved local binding until its owner chooses a Home Assistant replacement.
      const source = draft.source === "local" && sensorEntity === draft.entity ? "local" : "ha";
      const id = editing ? draft.id : createClockBarElement(draft.type, draft.group, current.items).id;
      const next: ClockBarElement = { ...draft, id, source, entity: sensorEntity,
        unit: unit.value, precision: Number(precision.select.value) };
      if (isClockBarSensor(next.type) && (!next.entity || (source === "ha" && !/^sensor\.[a-z0-9_]+$/.test(next.entity)))) {
        showError("Choose a Home Assistant sensor before saving.");
        return;
      }
      if (weather && !/^weather\.[a-z0-9_]+$/.test(next.entity)) {
        showError("Choose a Home Assistant weather entity before saving.");
        return;
      }
      if (!sensor) {
        if (!weather) next.entity = "";
        next.label = ""; next.unit = ""; next.source = "ha"; next.precision = 0; delete next.icon;
      }
      if (date) {
        const parts = date.value();
        if (!parts.length) { showError("Choose at least one date detail."); return; }
        if (parts.join() === DEFAULT_CLOCK_BAR_DATE_PARTS.join()) delete next.dateParts;
        else next.dateParts = parts;
      }
      if (prominence.select.value === "subtle") next.prominence = "subtle";
      else delete next.prominence;
      save.disabled = true;
      try {
        const items = editing ? current.items.map(item => item.id === draft.id ? next : item) : [...current.items];
        if (!editing) {
          const firstRight = draft.group === "right" ? items.findIndex(item => item.group === "right") : -1;
          items.splice(firstRight < 0 ? items.length : firstRight, 0, next);
        }
        if (await clockBar.saveLayout({ version: 1, items })) dependencies.close();
        else showError("The clock bar could not be saved. Please try again.");
      } catch (error) { showError(error instanceof Error ? error.message : "Could not save clock bar."); }
      finally { save.disabled = false; }
    });
    rightGroup.appendChild(save);
    actions.appendChild(rightGroup);
    (sensor || weather ? entity : prominence.select).focus();
  }
  async function remove(ids: readonly string[]): Promise<boolean> {
    return clockBar.saveLayout({ version: 1, items: clockBar.layout().items.filter(item => !ids.includes(item.id)) });
  }
  async function duplicate(ids: readonly string[]): Promise<boolean> {
    const layout = clockBar.layout();
    const originals = layout.items.filter(item => ids.includes(item.id));
    if (!originals.length || layout.items.length + originals.length > CLOCK_BAR_MAX_ITEMS) return false;
    const items = [...layout.items];
    const copies = originals.map(item => {
      const copy = { ...item, precision: Math.min(item.precision, 1), id: createClockBarElement(item.type, item.group, items).id };
      items.splice(items.indexOf(item) + 1, 0, copy);
      return copy;
    });
    if (!await clockBar.saveLayout({ version: 1, items })) return false;
    if (copies.length === 1 && copies[0]) open(copies[0].id);
    return true;
  }
  return { open, remove, duplicate };
}
