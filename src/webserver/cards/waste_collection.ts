import type { CardRegistry, CardUiServices } from "../application/card_registry";
import { iconSlug } from "../application/ui_primitives";
import {
  cardContractAllowInSubpage,
  cardContractCardLabel,
  cardContractDefaultConfig,
  cardContractDomains,
} from "../generated/card_contract";

// Shows the next waste collection date from a Home Assistant template sensor.

export function registerWasteCollectionCardTypes(registry: CardRegistry, cardUi: CardUiServices): void {
  registry.register("waste_collection", {
    label: () => cardContractCardLabel("waste_collection"),
    allowInSubpage: () => cardContractAllowInSubpage("waste_collection"),
    hideLabel: true,
    cardMetadata: { preview: { badge: "trash-can" } },
    defaultConfig: () => cardContractDefaultConfig("waste_collection"),
    onSelect: function (b) {
      const defaults: any = cardContractDefaultConfig("waste_collection");
      Object.keys(defaults).forEach(function (key) { (b as any)[key] = defaults[key]; });
    },
    renderSettings: function (panel, b, _slot, helpers) {
      const entity = helpers.renderCardEntityField(panel, b, helpers, {
        entity: {
          label: "Waste Sensor",
          idSuffix: "entity",
          placeholder: "e.g. sensor.mullabfuhr",
          domains: cardContractDomains("waste_collection"),
          requiredMessage: "Add the waste collection sensor before saving.",
        },
      });
      helpers.requireEntityDomain(entity.input, ["sensor"], "Choose a sensor entity (sensor.*).");

      helpers.renderCardIconPicker(panel, b, helpers, {
        value: b.icon || "Trash Can",
        onChange(button: typeof b, cardHelpers: typeof helpers, icon: string) {
          button.icon = icon;
          cardHelpers.saveField("icon", icon);
          cardUi.renderPreview();
        },
      });
    },
    renderPreview: function (b) {
      const icon = b.icon && b.icon !== "Auto" ? iconSlug(b.icon) : "trash-can";
      return {
        iconHtml: '<span class="sp-btn-icon mdi mdi-' + icon + '"></span>',
        labelHtml: '<span class="sp-btn-label">Tomorrow</span>',
        labelEditable: false,
      };
    },
  });
}
