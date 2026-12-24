import type { CardConfig } from "../contracts/types";
import { createColorSwatches } from "../components/color_swatches";
import { configOptionValue, setConfigOptionValue } from "../model/config_primitives";
import { powerColor, powerSummaries, requiresEnergyDashboard, setPowerColor } from "../model/power_card";
import type { ControlsFieldsFeature } from "./controls_fields";

// Use one swatch grid for the selected part. Each custom colour picker keeps
// its own selection, so a previous part's custom hex cannot leak into another.
export function addPowerColourControls(card: CardConfig, editor: HTMLElement, prefix: string,
    fields: Pick<ControlsFieldsFeature, "selectField">, save: () => void) {
  const target = fields.selectField("Colour for", prefix + "power-colour-part",
    [["card", "Card background"], ...powerSummaries.map(([id, name]) => [id, name])], "card");
  const normal = document.createElement("div");
  normal.className = "sp-card-color-editor";
  normal.append(...Array.from(editor.children));
  const part = document.createElement("div");
  part.className = "sp-power-colour-editor";
  editor.append(target.field, normal, part);
  const select: HTMLSelectElement = target.select;
  let last = "";
  function sync() {
    const integrated = !!configOptionValue(card.options, "energy_entity");
    for (const option of Array.from(select.options)) {
      option.hidden = option.disabled = !integrated && requiresEnergyDashboard(option.value);
    }
    if (select.selectedOptions[0]?.disabled) select.value = "card";
    const key = select.value;
    const hex = powerColor(card.options, key);
    const current = key + hex;
    if (last === current) return;
    last = current;
    normal.hidden = key !== "card";
    part.hidden = !normal.hidden;
    if (part.hidden) return;
    const resetPart = document.createElement("button");
    resetPart.type = "button";
    resetPart.className = "sp-secondary-btn";
    resetPart.textContent = "Default";
    resetPart.setAttribute("aria-pressed", String(!hex));
    const update = (value: string) => {
      card.options = setPowerColor(card.options, key, value);
      resetPart.setAttribute("aria-pressed", String(!value));
      last = key + value;
      save();
    };
    const presets = createColorSwatches(hex, update, "Power colour presets");
    resetPart.addEventListener("click", () => {
      update("");
      presets._syncColor("");
    });
    const hint = document.createElement("div");
    hint.className = "sp-apply-note";
    hint.textContent = ["solar", "grid", "battery"].includes(key)
      ? "By default, the circle and its outgoing flow use the screen’s Active Colour while supplying power. The circle is neutral otherwise."
      : "Applies to this card and the Power dashboard it opens. The default colour follows the display theme.";
    part.replaceChildren(presets, resetPart, hint);
  }
  select.addEventListener("change", sync);
  sync();
  return {
    sync,
    reset() {
      card.options = setConfigOptionValue(card.options, "rgb", "");
      last = "";
      sync();
    },
  };
}
