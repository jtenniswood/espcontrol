import type { CardRegistry } from "../application/card_registry";
import { cardContractAllowInSubpage, cardContractCardLabel, cardContractDefaultConfig, cardContractHidden, cardContractOptions } from "../generated/card_contract";
import { normalizeSavedConfigPower } from "../generated/saved_config_power";
import { decodePowerCardConfigV1, normalizePowerOptions, validPowerEntity } from "../model/power_card";
import { setConfigOption, setConfigOptionValue, preserveCardColorOptions } from "../model/config_primitives";
import type { ControlsFieldsFeature } from "../application/controls_fields";

export function registerPowerCardTypes(registry: CardRegistry, fields: Pick<ControlsFieldsFeature, "cardSensorPreviewHtml" | "cardBadgeLabelHtml">): void {
  registry.register("power", {
    label: () => cardContractCardLabel("power"),
    allowInSubpage: () => cardContractAllowInSubpage("power"),
    hidden: () => cardContractHidden("power"),
    cardMetadata: {},
    labelPlaceholder: "Power Dashboard",
    defaultConfig: () => cardContractDefaultConfig("power"),
    normalizeConfig: config => normalizeSavedConfigPower(config, normalizePowerOptions),
    onSelect: config => normalizeSavedConfigPower(config, normalizePowerOptions),
    renderSettings: (panel, card, _slot, helpers) => {
      const config = decodePowerCardConfigV1(card);
      const optionLabel = (name: string) => cardContractOptions("power").find(option => option.name === name)!.label;
      const sensors = [
        { key: "entity", label: "Home power", value: config.homeEntity, note: "Choose a live consumption sensor in W or kW. Leave blank if you have no home meter.", component: "", bit: 2 },
        { key: "solar_entity", label: optionLabel("solar_entity"), value: config.solarEntity, note: "Use positive solar production in W or kW.", component: "solar", bit: 1 },
        { key: "grid_entity", label: optionLabel("grid_entity"), value: config.gridEntity, note: "Use a net power sensor in W or kW. Positive means importing.", component: "grid", bit: 4 },
        { key: "battery_entity", label: optionLabel("battery_entity"), value: config.batteryEntity, note: "Use a net power sensor in W or kW. Positive means discharging.", component: "battery", bit: 8 },
        { key: "battery_soc_entity", label: optionLabel("battery_soc_entity") + " (optional)", value: config.batterySocEntity, note: "Battery level from 0 to 100%.", component: "", bit: 8 },
      ];
      const sensorFields: Array<{ bit: number; field: HTMLElement; input: HTMLInputElement }> = [];
      for (const sensor of sensors) {
        const included = (config.installedComponents & sensor.bit) !== 0;
        const present = sensor.component ? helpers.toggleRow(
          sensor.component[0]!.toUpperCase() + sensor.component.slice(1) + " included in system",
          helpers.idPrefix + "power-include-" + sensor.component, included) : null;
        if (present) {
          const componentField = document.createElement("div");
          componentField.className = "sp-field";
          componentField.appendChild(present.row);
          panel.appendChild(componentField);
        }
        const field = helpers.entityField(sensor.label, helpers.idPrefix + "power-" + sensor.key,
          sensor.value, "sensor." + (sensor.key === "entity" ? "home_power" : sensor.key.replace("_entity", "")),
          ["sensor"], null, false);
        panel.appendChild(field.field);
        field.field.hidden = !included;
        field.input.disabled = !included;
        if (present) present.input.addEventListener("change", () => {
          card.options = preserveCardColorOptions(card.options, normalizePowerOptions(setConfigOption(card.options,
            "exclude_" + sensor.component, !present.input.checked)));
          const mask = decodePowerCardConfigV1(card).installedComponents;
          for (const control of sensorFields) {
            control.field.hidden = !(mask & control.bit);
            control.input.disabled = !(mask & control.bit);
          }
          helpers.saveField("options", card.options);
        });
        sensorFields.push({ bit: sensor.bit, field: field.field, input: field.input });
        if (sensor.key === "entity") helpers.markCardPrimaryField(field.field, "entity");
        helpers.requireField(field.input, "Choose a sensor entity (sensor.*) for " + sensor.label + ".", undefined,
          (value: string) => field.input.disabled || !value.trim() || validPowerEntity(value));
        const sync = () => {
          const value = helpers.entityValue(field.input).trim();
          if (sensor.key === "entity") card.entity = value;
          else card.options = preserveCardColorOptions(card.options,
            normalizePowerOptions(setConfigOptionValue(card.options, sensor.key, value)));
          helpers.saveField(sensor.key === "entity" ? "entity" : "options", sensor.key === "entity" ? card.entity : card.options);
        };
        field.input.addEventListener("input", sync);
        field.input.addEventListener("change", sync);
        const note = document.createElement("div");
        note.className = "sp-apply-note";
        note.textContent = sensor.note;
        field.field.appendChild(note);
        if (sensor.component === "grid" || sensor.component === "battery") {
          const name = sensor.component === "grid" ? "invert_grid" : "invert_battery";
          const toggle = helpers.toggleRow(optionLabel(name), helpers.idPrefix + "power-" + name,
            name === "invert_grid" ? config.invertGrid : config.invertBattery);
          panel.appendChild(toggle.row);
          toggle.row.hidden = !included;
          toggle.input.disabled = !included;
          sensorFields.push({ bit: sensor.bit, field: toggle.row, input: toggle.input });
          toggle.input.addEventListener("change", () => {
            card.options = preserveCardColorOptions(card.options,
              normalizePowerOptions(setConfigOption(card.options, name, toggle.input.checked)));
            helpers.saveField("options", card.options);
          });
        }
      }
    },
    renderPreview: (card, helpers) => {
      const { installedComponents } = decodePowerCardConfigV1(card);
      return {
        buttonClass: "sp-power-card",
        iconHtml: fields.cardSensorPreviewHtml(card, helpers, "--", "W"),
        labelHtml: fields.cardBadgeLabelHtml(helpers, card.label || "Power Dashboard", null,
          installedComponents & 12 ? "Unavailable" : ""),
      };
    },
  });
}
