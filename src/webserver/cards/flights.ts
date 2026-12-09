import type { CardRegistry, CardUiServices } from "../application/card_registry";
import { iconSlug } from "../application/ui_primitives";
import { FLIGHTS_TITLES } from "../generated/flights_titles";
import { state } from "../state/app_instance";
import { RADAR_MAP_RANGE, radarMapPreview, readRadarMap, validRadarMap, validRadarMapEntity } from "../model/flights_radar_map";
import { configOptionValue, setConfigOptionValue } from "../model/config_primitives";
import {
  cardContractAllowInSubpage,
  cardContractCardLabel,
  cardContractDefaultConfig,
  cardContractDomains,
} from "../generated/card_contract";

// Shows a flight count from a Home Assistant sensor, or a live radar of
// nearby aircraft from the Flightradar24 sensor.

const AREA_VIEWS = {
  current: { sensor: "sensor.flightradar24_current_in_area", template: "sensor.espcontrol_flights", icon: "material-symbol-travel" },
  entered: { sensor: "sensor.flightradar24_entered_area", template: "sensor.espcontrol_flights_entered", icon: "material-symbol-connecting-airports" },
  exited: { sensor: "sensor.flightradar24_exited_area", template: "sensor.espcontrol_flights_exited", icon: "material-symbol-airplanemode-inactive" },
  radar_view: { sensor: "sensor.flightradar24_current_in_area", template: "sensor.espcontrol_flight_radar", icon: "material-symbol-travel" },
};

const RADAR_RANGES: [string, string][] = [
  ["auto", "Automatic"], ["5", "5 km"], ["10", "10 km"], ["25", "25 km"], ["50", "50 km"], ["100", "100 km"],
];

// Static sample for the setup-page preview, drawn like the panel: one colour per
// plane (the panel's first three), a fading track behind each, nose on heading.
const RADAR_PLANE_SHAPE = "0,-4.5 .8,-2.5 .8,-.8 4.5,1 4.5,1.8 .8,1 .8,3 2,4 2,4.6 0,4.1 " +
  "-2,4.6 -2,4 -.8,3 -.8,1 -4.5,1.8 -4.5,1 -.8,-.8 -.8,-2.5";
const RADAR_PREVIEW_PLANES = [
  { color: "#FF9F43", x: 68, y: 30, heading: 240, track: "87,22 82,23 75,26" },
  { color: "#2ED8C3", x: 28, y: 62, heading: 30, track: "22,79 23,73 25,67" },
  { color: "#FF6B9D", x: 57, y: 78, heading: 100, track: "34,72 41,74 49,77" },
];
const RADAR_PREVIEW_HTML = '<svg class="sp-flights-radar" viewBox="0 0 100 100" aria-hidden="true">' +
  '<circle cx="50" cy="50" r="48"/><circle cx="50" cy="50" r="24"/>' +
  '<circle class="sp-flights-radar-home" cx="50" cy="50" r="2"/>' +
  RADAR_PREVIEW_PLANES.map((p) =>
    '<polyline class="sp-flights-radar-track" style="stroke:' + p.color + '" points="' + p.track + " " + p.x + "," + p.y + '"/>' +
    '<polygon class="sp-flights-radar-plane" style="fill:' + p.color + '" points="' + RADAR_PLANE_SHAPE +
    '" transform="translate(' + p.x + " " + p.y + ") rotate(" + p.heading + ') scale(.9)"/>').join("") +
  "</svg>";

function flightsViewTitles() {
  return FLIGHTS_TITLES[state.language as keyof typeof FLIGHTS_TITLES] ?? FLIGHTS_TITLES.en;
}

function usesViewTitle(label: string, options: string, area: keyof typeof AREA_VIEWS): boolean {
  return label === FLIGHTS_TITLES.en[area] || (!label && configOptionValue(options, "title_source") !== "sensor");
}

function flightsArea(options: string): keyof typeof AREA_VIEWS {
  const area = configOptionValue(options, "area");
  return area === "entered" || area === "exited" || area === "radar_view" ? area : "current";
}

function flightsCustomIcon(icon: string, options: string): string {
  return icon && icon !== "Auto" && configOptionValue(options, "icon_source") === "custom" ? icon : "";
}

export function registerFlightsCardTypes(registry: CardRegistry, cardUi: CardUiServices): void {
  registry.register("flights", {
    label: () => cardContractCardLabel("flights"),
    allowInSubpage: () => cardContractAllowInSubpage("flights"),
    hideLabel: true,
    cardMetadata: { preview: { badge: "material-symbol-travel" } },
    defaultConfig: () => cardContractDefaultConfig("flights"),
    onSelect: function (b) {
      const defaults: any = cardContractDefaultConfig("flights");
      Object.keys(defaults).forEach(function (key) { (b as any)[key] = defaults[key]; });
    },
    renderSettings: function (panel, b, _slot, helpers) {
      const area = flightsArea(b.options);
      const viewTitles = flightsViewTitles();
      helpers.renderCardModeSelector(panel, b, helpers, {
        mode: {
          label: "Area view",
          idSuffix: "flights-area",
          options: Object.entries(FLIGHTS_TITLES.en),
          value: area,
          onChange(this: HTMLSelectElement, button: typeof b, cardHelpers: typeof helpers) {
            const useDefault = usesViewTitle(button.label, button.options, area);
            button.options = setConfigOptionValue(button.options, "area",
              this.value === "current" ? "" : this.value);
            const nextArea = flightsArea(button.options);
            if (useDefault) {
              button.label = FLIGHTS_TITLES.en[nextArea];
              cardHelpers.saveField("label", button.label);
            }
            const previousEntity = button.entity;
            if (previousEntity === AREA_VIEWS[area].template) {
              button.entity = nextArea === "radar_view" ? AREA_VIEWS[nextArea].sensor : AREA_VIEWS[nextArea].template;
            } else if (!previousEntity || previousEntity === AREA_VIEWS[area].sensor) {
              button.entity = AREA_VIEWS[nextArea].sensor;
            }
            if (button.entity !== previousEntity) {
              cardHelpers.saveField("entity", button.entity);
            }
            cardHelpers.saveField("options", button.options);
            cardUi.renderPreview();
            cardUi.renderButtonSettings();
          },
        },
      });

      const entity = helpers.renderCardEntityField(panel, b, helpers, {
        entity: {
          label: "Flights Sensor",
          idSuffix: "entity",
          placeholder: "e.g. " + AREA_VIEWS[area].sensor,
          domains: cardContractDomains("flights"),
          requiredMessage: "Add the Flights sensor before saving.",
        },
      });
      helpers.requireEntityDomain(entity.input, ["sensor"], "Choose a sensor entity (sensor.*).");

      if (area === "radar_view") {
        const range = configOptionValue(b.options, "range");
        const rangeField = helpers.selectField("Radar Range", helpers.idPrefix + "flights-range", RADAR_RANGES,
          RADAR_RANGES.some(([value]) => value === range) ? range : "auto",
          function (this: HTMLSelectElement) {
            b.options = setConfigOptionValue(b.options, "range", this.value === "auto" ? "" : this.value);
            helpers.saveField("options", b.options);
            cardUi.renderPreview();
          });
        panel.appendChild(rangeField.field);

        const mapField = document.createElement("div");
        const direct = helpers.toggleRow("Use OpenStreetMap", helpers.idPrefix + "radar-osm",
          configOptionValue(b.options, "radar_osm") === "1");
        const privacy = document.createElement("p");
        privacy.className = "sp-setting-note";
        privacy.textContent = "The display downloads and caches map tiles for the area around your Home Assistant home zone from OpenStreetMap.";
        const custom = document.createElement("div");
        const mapEntity = helpers.entityField("Home Assistant map", helpers.idPrefix + "radar-map-entity",
          configOptionValue(b.options, "radar_map_entity"), "e.g. image.home_basemap_25km", ["image", "camera"]);
        helpers.requireField(mapEntity.input, "Choose an image or camera entity.",
          () => rangeField.select.value === RADAR_MAP_RANGE && !direct.input.checked && !!mapEntity.input.value.trim(), validRadarMapEntity);
        mapEntity.input.addEventListener("change", () => {
          b.options = setConfigOptionValue(b.options, "radar_map_entity", mapEntity.input.value.trim());
          helpers.saveField("options", b.options);
        });
        const credit = helpers.toggleRow("OpenStreetMap attribution", helpers.idPrefix + "radar-osm-credit",
          configOptionValue(b.options, "radar_osm_credit") === "1");
        credit.input.addEventListener("change", () => {
          b.options = setConfigOptionValue(b.options, "radar_osm_credit", credit.input.checked ? "1" : "");
          helpers.saveField("options", b.options);
        });
        const mapInput = document.createElement("input");
        mapInput.type = "file";
        mapInput.accept = "image/png,image/jpeg,image/webp";
        mapInput.id = helpers.idPrefix + "radar-map";
        const mapLabel = document.createElement("label");
        mapLabel.htmlFor = mapInput.id;
        mapLabel.textContent = "Map background";
        const hint = document.createElement("p");
        hint.className = "sp-setting-note";
        hint.textContent = "Use a square, north-up map covering 50 × 50 km around Home Assistant’s home zone.";
        const mapStatus = document.createElement("p");
        mapStatus.className = "sp-setting-note";
        mapStatus.setAttribute("role", "status");
        const remove = document.createElement("button");
        remove.type = "button";
        remove.textContent = "Remove map";
        remove.className = "sp-btn-secondary";
        const saveMap = (map: string) => {
          b.options = setConfigOptionValue(b.options, "radar_map", map);
          helpers.saveField("options", b.options);
          remove.hidden = !map;
          cardUi.renderPreview();
        };
        remove.hidden = !validRadarMap(configOptionValue(b.options, "radar_map"));
        remove.addEventListener("click", () => {
          saveMap("");
          mapStatus.textContent = "";
        });
        mapInput.addEventListener("change", async () => {
          const file = mapInput.files?.[0];
          if (!file) return;
          mapInput.disabled = true;
          try {
            const map = await readRadarMap(file);
            if (!mapField.isConnected) return;
            saveMap(map);
            mapStatus.textContent = "Map ready to save.";
          } catch (error) {
            mapStatus.textContent = error instanceof Error ? error.message : "Could not read the map image.";
          } finally {
            mapInput.disabled = false;
            mapInput.value = "";
          }
        });
        const syncMapField = () => { mapField.hidden = rangeField.select.value !== RADAR_MAP_RANGE; };
        rangeField.select.addEventListener("change", syncMapField);
        const syncSource = () => {
          custom.hidden = direct.input.checked;
          privacy.hidden = !direct.input.checked;
        };
        direct.input.addEventListener("change", () => {
          b.options = setConfigOptionValue(b.options, "radar_osm", direct.input.checked ? "1" : "");
          helpers.saveField("options", b.options);
          syncSource();
          cardUi.renderPreview();
        });
        syncSource();
        custom.append(mapEntity.field, mapLabel, mapInput, hint, credit.row, mapStatus, remove);
        mapField.append(direct.row, privacy, custom);
        panel.appendChild(mapField);
        syncMapField();
      }

      helpers.renderCardIconPicker(panel, b, helpers, {
        value: flightsCustomIcon(b.icon, b.options) || "Auto",
        onChange(button: typeof b, cardHelpers: typeof helpers, icon: string) {
          button.options = setConfigOptionValue(button.options, "icon_source", icon === "Auto" ? "" : "custom");
          cardHelpers.saveField("options", button.options);
          cardUi.renderPreview();
        },
      });

      const title = helpers.renderCardTextField(panel, b, helpers, {
        label: "Title",
        idSuffix: "label",
        bindName: "",
        value: usesViewTitle(b.label, b.options, area) ? viewTitles[area] : b.label,
        placeholder: "Home Assistant sensor name",
      });
      const updateTitle = () => {
        const text = title.input.value;
        b.label = text === viewTitles[area] ? FLIGHTS_TITLES.en[area] : text;
        b.options = setConfigOptionValue(b.options, "title_source", text ? "" : "sensor");
        helpers.saveField("label", b.label);
        cardUi.renderPreview();
      };
      title.input.addEventListener("input", updateTitle);
      title.input.addEventListener("change", updateTitle);

    },
    renderPreview: function (b, helpers) {
      const entityName = b.entity?.replace(/^sensor\./, "").replace(/_/g, " ");
      const area = flightsArea(b.options);
      const customIcon = flightsCustomIcon(b.icon, b.options);
      const name = usesViewTitle(b.label, b.options, area) ? flightsViewTitles()[area] : b.label || (entityName
        ? entityName[0].toUpperCase() + entityName.slice(1)
        : "Flights");
      if (area === "radar_view") {
        const map = configOptionValue(b.options, "range") === RADAR_MAP_RANGE && configOptionValue(b.options, "radar_osm") !== "1"
          ? radarMapPreview(configOptionValue(b.options, "radar_map")) : "";
        const background = map
          ? '<span class="sp-flights-radar-map" aria-hidden="true" style="mask-image:url(' + map + ')"></span>'
          : "";
        return {
          buttonClass: "sp-flights-card sp-flights-card-radar" + (map ? " sp-flights-card-radar-cover" : ""),
          iconHtml: background + (map ? RADAR_PREVIEW_HTML.replace('aria-hidden="true"', 'aria-hidden="true" preserveAspectRatio="xMidYMid slice"') : RADAR_PREVIEW_HTML) + '<span class="sp-flights-reading">' +
            '<span class="sp-flights-count">3</span>' +
            '<span class="sp-flights-sublabel sp-card-sublabel">' + helpers.escHtml(name) + '</span></span>',
          labelHtml: "",
          labelEditable: false,
        };
      }
      return {
        buttonClass: "sp-flights-card",
        iconHtml: '<span class="sp-flights-reading">' +
          '<span class="mdi mdi-' + (customIcon ? iconSlug(customIcon) : AREA_VIEWS[area].icon) + '" aria-hidden="true"></span>' +
          '<span class="sp-flights-count">3</span>' +
          '<span class="sp-flights-sublabel sp-card-sublabel">' + helpers.escHtml(name) + '</span></span>',
        labelHtml: "",
        labelEditable: false,
      };
    },
  });
}
