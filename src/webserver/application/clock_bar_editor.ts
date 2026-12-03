import { state } from "../state/app_instance";
import { CLOCK_BAR_CATALOG, CLOCK_BAR_MAX_ITEMS, createClockBarElement, isClockBarSensor, moveClockBarElement,
  type ClockBarElement, type ClockBarGroup, type ClockBarType } from "../model/clock_bar";
import type { ClockBarFeature } from "./clock_bar_state";
import type { UiRuntimeState } from "./state";
import type { ControlsFieldsFeature } from "./controls_fields";
import type { ControlsShellFeature } from "./controls_shell";

const positions: [ClockBarGroup, string][] = [["left", "Left"], ["middle", "Centre"], ["right", "Right"]];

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
  function select(id: string, entries: [string, string][], current: string) {
    const input = document.createElement("select"); input.id = id; input.className = "sp-select";
    for (const [value, text] of entries) { const option = document.createElement("option"); option.value = value; option.textContent = text; input.appendChild(option); }
    input.value = current; return input;
  }
  function manage(focusId?: string) {
    if (dependencies.locked() || !state.clockBarLayoutSupported) return;
    const layout = clockBar.layout();
    const panel = showPanel("Manage clock bar");
    const controls = document.createElement("fieldset");
    controls.className = "sp-clockbar-manager";
    controls.setAttribute("aria-label", "Clock bar elements");
    const error = document.createElement("p");
    error.className = "sp-field-hint";
    error.setAttribute("role", "alert");
    panel.append(error, controls);

    for (const [group, name] of positions) {
      const heading = document.createElement("h3");
      heading.textContent = name;
      controls.appendChild(heading);
      const items = layout.items.filter(item => item.group === group);
      if (!items.length) {
        const empty = document.createElement("p");
        empty.className = "sp-field-hint";
        empty.textContent = "No elements";
        controls.appendChild(empty);
      }
      for (const [index, item] of items.entries()) {
        const row = document.createElement("div");
        row.className = "sp-clockbar-manager-row";
        const label = item.label || CLOCK_BAR_CATALOG[item.type].label;
        const edit = document.createElement("button");
        edit.type = "button";
        edit.className = "sp-secondary-btn sp-clockbar-manager-item";
        edit.textContent = label;
        edit.addEventListener("click", () => open(item.id));
        const hidden = els.clockBarItems?.[item.id]?.dataset.overflow === "true";
        if (item.entity || hidden) {
          const detail = document.createElement("small");
          detail.textContent = [item.entity, hidden ? "Hidden to fit" : ""].filter(Boolean).join(" · ");
          edit.appendChild(detail);
        }
        const position = select("sp-clockbar-position-" + item.id, positions, group);
        position.setAttribute("aria-label", "Alignment for " + label);
        async function move(destination: ClockBarGroup, before?: string) {
          position.value = group;
          if (dependencies.locked() || state.clockBarLayoutSaving) return;
          controls.disabled = true;
          error.textContent = "";
          try {
            const next = moveClockBarElement(clockBar.layout(), item.id, destination, before);
            if (await clockBar.saveLayout(next)) {
              if (panel.isConnected && els.settingsOverlay?.classList.contains("sp-visible")) manage(item.id);
            } else {
              error.textContent = "Could not move this element. Try again.";
            }
          } catch (reason) {
            error.textContent = reason instanceof Error ? reason.message : "Could not move this element. Try again.";
          } finally {
            controls.disabled = false;
          }
        }
        position.addEventListener("change", () => void move(position.value as ClockBarGroup));
        row.append(edit, position);
        for (const earlier of [true, false]) {
          const order = document.createElement("button");
          order.type = "button";
          order.className = "sp-secondary-btn";
          order.textContent = earlier ? "↑" : "↓";
          order.title = "Move " + label + (earlier ? " earlier" : " later");
          order.setAttribute("aria-label", order.title);
          order.disabled = earlier ? index === 0 : index === items.length - 1;
          order.addEventListener("click", () => void move(group, items[earlier ? index - 1 : index + 2]?.id));
          row.appendChild(order);
        }
        controls.appendChild(row);
      }
    }
    const add = document.createElement("button");
    add.type = "button";
    add.className = "sp-action-btn sp-save-btn";
    add.disabled = layout.items.length >= CLOCK_BAR_MAX_ITEMS;
    add.textContent = add.disabled ? "12-element limit reached" : "Add element";
    add.addEventListener("click", () => open());
    controls.appendChild(add);
    if (focusId) document.getElementById("sp-clockbar-position-" + focusId)?.focus();
    else controls.querySelector("button")?.focus();
  }
  function open(id?: string) {
    if (dependencies.locked() || !state.clockBarLayoutSupported) return;
    const layout = clockBar.layout();
    const selected = layout.items.find(item => item.id === id);
    const draft = selected ? { ...selected } : createClockBarElement("temperature", "left", layout.items);
    const panel = showPanel(selected ? "Edit clock bar element" : "Add clock bar element");
    const error = document.createElement("p"); error.className = "sp-banner sp-error"; error.hidden = true;
    error.setAttribute("role", "alert");
    const showError = (message: string) => { error.textContent = message; error.hidden = false; };
    const { selectField, fieldWithControl, textInput } = dependencies.fields;
    const type = selectField("Element", "sp-clockbar-add-type",
      clockBar.availableTypes().map(key => [key, CLOCK_BAR_CATALOG[key].label]), draft.type);
    const entity = dependencies.entityInput("sp-clockbar-entity", draft.entity, "sensor.room_temperature", ["sensor"]);
    entity.maxLength = 120;
    const entityField = fieldWithControl("Home Assistant sensor", entity.id, entity);
    const unit = textInput("sp-clockbar-unit", draft.unit, "e.g. °C");
    unit.maxLength = 12;
    const unitField = fieldWithControl("Unit", unit.id, unit);
    const precision = selectField("Unit Precision", "sp-clockbar-precision",
      [["0", "10"], ["1", "10.2"]], String(Math.min(draft.precision, 1)));
    panel.append(type.field, entityField, unitField, precision.field, error);
    function updateFields() {
      const sensor = isClockBarSensor(type.select.value);
      for (const field of [entityField, unitField, precision.field]) field.hidden = !sensor;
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
      actions.appendChild(button("Delete", "sp-delete-btn", async () => { if (await remove(selected.id)) dependencies.close(); }, "trash-can-outline"));
      const duplicateButton = button("Duplicate", "sp-hide-btn", async () => { await duplicate(selected.id); }, "content-copy");
      duplicateButton.disabled = layout.items.length >= CLOCK_BAR_MAX_ITEMS;
      rightGroup.appendChild(duplicateButton);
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
      save.disabled = true;
      try {
        const current = clockBar.layout();
        const items = selected ? current.items.map(item => item.id === selected.id ? next : item) : [...current.items, next];
        if (await clockBar.saveLayout({ version: 1, items })) dependencies.close();
        else showError("The clock bar could not be saved. Please try again.");
      } catch (error) { showError(error instanceof Error ? error.message : "Could not save clock bar."); }
      finally { save.disabled = false; }
    });
    rightGroup.appendChild(save);
    actions.appendChild(rightGroup);
    type.select.focus();
  }
  async function remove(id: string): Promise<boolean> {
    return clockBar.saveLayout({ version: 1, items: clockBar.layout().items.filter(item => item.id !== id) });
  }
  async function duplicate(id: string) {
    const layout = clockBar.layout(); const item = layout.items.find(item => item.id === id);
    if (!item || layout.items.length >= CLOCK_BAR_MAX_ITEMS) return;
    const copy = { ...item, precision: Math.min(item.precision, 1), id: createClockBarElement(item.type, item.group, layout.items).id };
    const items = [...layout.items]; items.splice(items.indexOf(item) + 1, 0, copy);
    if (await clockBar.saveLayout({ version: 1, items })) open(copy.id);
  }
  return { open, manage, remove, duplicate };
}
