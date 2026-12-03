import { state } from "../state/app_instance";
import { CLOCK_BAR_CATALOG, CLOCK_BAR_MAX_ITEMS, createClockBarElement, isClockBarSensor,
  type ClockBarElement, type ClockBarGroup, type ClockBarType } from "../model/clock_bar";
import type { ClockBarFeature } from "./clock_bar_state";
import type { UiRuntimeState } from "./state";
import type { ControlsFieldsFeature } from "./controls_fields";
import type { ControlsShellFeature } from "./controls_shell";

export function createClockBarEditor(runtime: UiRuntimeState, clockBar: ClockBarFeature, dependencies: {
  entityInput(id: string, value: string, placeholder: string, domains: string[]): HTMLInputElement;
  fields: Pick<ControlsFieldsFeature, "selectField" | "fieldWithControl" | "textInput">;
  createActionButton: ControlsShellFeature["createActionButton"];
  locked(): boolean;
  close(): void;
}) {
  const els = runtime.els;
  function showPanel(heading: string) {
    const container = els.buttonSettings as HTMLElement;
    container.replaceChildren();
    els.settingsOverlay?.classList.add("sp-visible");
    const title = document.createElement("div");
    title.className = "sp-section-title";
    title.textContent = heading;
    container.appendChild(title);
    const panel = document.createElement("div"); panel.className = "sp-panel"; container.appendChild(panel);
    return panel;
  }
  function open(id?: string, group: ClockBarGroup = "left") {
    if (dependencies.locked() || !state.clockBarLayoutSupported) return;
    const layout = clockBar.layout();
    const selected = layout.items.find(item => item.id === id);
    const draft = selected ? { ...selected } : createClockBarElement("temperature", group, layout.items);
    const panel = showPanel(selected ? "Edit clock bar element" : "Add clock bar element");
    const error = document.createElement("p"); error.className = "sp-banner sp-error"; error.hidden = true;
    error.setAttribute("role", "alert");
    const showError = (message: string) => { error.textContent = message; error.hidden = false; };
    const { selectField, fieldWithControl, textInput } = dependencies.fields;
    const typeOptions = clockBar.availableTypes()
      .sort((a, b) => CLOCK_BAR_CATALOG[a].label.localeCompare(CLOCK_BAR_CATALOG[b].label, "en"))
      .map(key => [key, CLOCK_BAR_CATALOG[key].label]);
    const type = selectField("Type", "sp-clockbar-add-type", typeOptions, draft.type);
    const entity = dependencies.entityInput("sp-clockbar-entity", draft.entity, "sensor.room_temperature", ["sensor"]);
    entity.maxLength = 120;
    const entityField = fieldWithControl("Home Assistant sensor", entity.id, entity);
    const unit = textInput("sp-clockbar-unit", draft.unit, "e.g. °C");
    unit.maxLength = 12;
    const unitField = fieldWithControl("Unit", unit.id, unit);
    const precision = selectField("Unit Precision", "sp-clockbar-precision",
      [["0", "10"], ["1", "10.2"]], String(Math.min(draft.precision, 1)));
    const prominence = selectField("Prominence", "sp-clockbar-prominence",
      [["normal", "Normal"], ["subtle", "Subtle"]], draft.prominence ?? "normal");
    panel.append(type.field, entityField, unitField, precision.field, prominence.field, error);
    function updateFields() {
      const sensor = isClockBarSensor(type.select.value);
      const battery = type.select.value === "battery";
      const displaysNumber = sensor && !battery;
      prominence.field.hidden = !battery;
      entityField.hidden = !sensor;
      unitField.hidden = !displaysNumber;
      precision.field.hidden = !displaysNumber;
    }
    type.select.addEventListener("change", () => {
      const definition = CLOCK_BAR_CATALOG[type.select.value as ClockBarType];
      unit.value = definition.unit;
      precision.select.value = String(definition.precision);
      updateFields();
    });
    updateFields();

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
    if (selected) {
      actions.classList.add("sp-has-delete");
      actions.appendChild(button("Delete", "sp-delete-btn", async () => { if (await remove([selected.id])) dependencies.close(); }, "trash-can-outline"));
    }
    const save = button(selected ? "Save" : "Add element", "sp-save-btn", async () => {
      if (!selected && layout.items.length >= CLOCK_BAR_MAX_ITEMS) { showError("A clock bar supports up to 12 elements."); return; }
      const sensorEntity = entity.value.trim();
      // Retain a saved local binding until its owner chooses a Home Assistant replacement.
      const source = selected?.source === "local" && sensorEntity === selected.entity ? "local" : "ha";
      const next: ClockBarElement = { ...draft, type: type.select.value, source, entity: sensorEntity,
        unit: unit.value, precision: Number(precision.select.value) };
      if (isClockBarSensor(next.type) && (!next.entity || (source === "ha" && !/^sensor\.[a-z0-9_]+$/.test(next.entity)))) {
        showError("Choose a Home Assistant sensor before saving.");
        return;
      }
      if (!isClockBarSensor(next.type)) { next.entity = ""; next.label = ""; next.unit = ""; next.source = "ha"; next.precision = 0; delete next.icon; }
      if (next.type === "battery" && prominence.select.value === "subtle") next.prominence = "subtle";
      else delete next.prominence;
      save.disabled = true;
      try {
        const current = clockBar.layout();
        const items = selected ? current.items.map(item => item.id === selected.id ? next : item) : [...current.items];
        if (!selected) {
          const firstRight = group === "right" ? items.findIndex(item => item.group === "right") : -1;
          items.splice(firstRight < 0 ? items.length : firstRight, 0, next);
        }
        if (await clockBar.saveLayout({ version: 1, items })) dependencies.close();
        else showError("The clock bar could not be saved. Please try again.");
      } catch (error) { showError(error instanceof Error ? error.message : "Could not save clock bar."); }
      finally { save.disabled = false; }
    });
    rightGroup.appendChild(save);
    actions.appendChild(rightGroup);
    type.select.focus();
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
