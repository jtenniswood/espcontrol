import { createTypePickerOption } from "./ui_primitives";
import { state } from "../state/app_instance";
import { CLOCK_BAR_CATALOG, CLOCK_BAR_MAX_ITEMS, createClockBarElement, isClockBarSensor,
  type ClockBarElement, type ClockBarGroup, type ClockBarType } from "../model/clock_bar";
import type { ClockBarFeature } from "./clock_bar_state";
import type { UiRuntimeState } from "./state";
import type { ControlsFieldsFeature } from "./controls_fields";
import type { ControlsShellFeature } from "./controls_shell";

const clockBarTypeTiles: Record<ClockBarType, { icon: string; description: string }> = {
  temperature: { icon: "thermometer", description: "Show a temperature sensor reading." },
  humidity: { icon: "water-percent", description: "Show relative humidity." },
  battery: { icon: "battery-medium", description: "Show the charge level of a battery sensor." },
  power: { icon: "lightning-bolt", description: "Show current power use or production." },
  energy: { icon: "meter-electric", description: "Show accumulated energy use or production." },
  illuminance: { icon: "weather-sunny", description: "Show the light level in lux." },
  pressure: { icon: "gauge", description: "Show a pressure sensor reading." },
  co2: { icon: "leaf", description: "Show the carbon dioxide level." },
  weather: { icon: "weather-partly-cloudy", description: "Show the current weather as an icon." },
  time: { icon: "clock-outline", description: "Show the current time." },
  date: { icon: "calendar-blank-outline", description: "Show the current date, e.g. 18 Dec." },
  network: { icon: "cog", description: "Show connection status and open panel settings." },
  night: { icon: "weather-night", description: "Show when night mode is active." },
  device_battery: { icon: "battery", description: "Show the panel’s own battery charge." },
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
    els.settingsOverlay?.querySelector(".sp-settings-modal")?.classList.toggle("sp-card-type-picker-open", picker);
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
    const grid = document.createElement("div");
    grid.id = "sp-clockbar-type-picker";
    grid.className = "sp-card-type-grid";
    const types = clockBar.availableTypes().sort((a, b) =>
      CLOCK_BAR_CATALOG[a].label.localeCompare(CLOCK_BAR_CATALOG[b].label, "en"));
    for (const type of types) {
      const label = CLOCK_BAR_CATALOG[type].label;
      const option = createTypePickerOption({ label, ...clockBarTypeTiles[type] });
      option.setAttribute("aria-label", label);
      option.addEventListener("click", () => {
        if (!dependencies.locked() && !state.clockBarLayoutSaving) {
          showForm(createClockBarElement(type, group, clockBar.layout().items), false);
        }
      });
      grid.appendChild(option);
    }
    panel.appendChild(grid);
    grid.querySelector("button")?.focus();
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
    panel.append(entityField, unitField, precision.field, prominence.field, error);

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
