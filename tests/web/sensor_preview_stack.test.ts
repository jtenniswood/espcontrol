import { createCardRegistry } from "../../src/webserver/application/card_registry";
import { createConfigSensorOptionsFeature } from "../../src/webserver/application/config_sensor_options";
import { createControlsFieldsFeature } from "../../src/webserver/application/controls_fields";

function truthy(actual: any, message: string): void {
  if (!actual) throw new Error(message);
}

function falsy(actual: any, message: string): void {
  if (actual) throw new Error(`${message}: received ${String(actual)}`);
}

function escHtml(value: any): string {
  const entities: Record<string, string> = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" };
  return String(value).replace(/[&<>"]/g, (character: string) => entities[character] ?? character);
}

// The setup page previews the Sensor card with the same markup the device uses, so a
// card that names a second entity has to show that reading under the value, and a
// card without one must keep the plain single-number preview.
export function runSensorPreviewStackTests(): void {
  const registry = createCardRegistry();
  const sensorOptions = createConfigSensorOptionsFeature(registry);
  const fields = createControlsFieldsFeature(
    registry,
    sensorOptions,
    { createDisclosureChevron: () => null } as any,
    { postNumber: async () => {} } as any,
  );
  // cardLargeNumbersActiveForCardSize() only reads these two fields for a size-1 card.
  const helpers: any = { escHtml, cardSize: "1" };
  const card: any = { type: "sensor", options: "" };

  const plain = fields.cardSensorPreviewHtml(card, helpers, "22", "°C");
  falsy(plain.includes("sp-sensor-stack"), "a single reading keeps the preview unwrapped");
  falsy(plain.includes("sp-sensor-reading"), "a single reading draws no second value");
  truthy(plain.includes(">22<"), "the value is still previewed");
  truthy(plain.includes(">°C<"), "the unit is still previewed");

  const dual = fields.cardSensorPreviewHtml(card, helpers, "22", "°C", undefined, undefined, "47 %");
  truthy(dual.includes('class="sp-sensor-stack"'), "a second reading wraps the preview");
  truthy(dual.includes('class="sp-sensor-reading">47 %<'), "the second reading is previewed");
  truthy(dual.indexOf("sp-sensor-value") < dual.indexOf("sp-sensor-reading"),
    "the second reading follows the value");
  truthy(dual.includes(">22<") && dual.includes(">°C<"), "the value survives the second reading");

  // The device drops the reading for the modes without a large number; the preview
  // passes an empty string in that case and must fall back to the plain markup.
  const empty = fields.cardSensorPreviewHtml(card, helpers, "22", "°C", undefined, undefined, "");
  falsy(empty.includes("sp-sensor-stack"), "an empty second reading keeps the preview unwrapped");

  const escaped = fields.cardSensorPreviewHtml(card, helpers, "22", "°C", undefined, undefined, '<b>&"');
  falsy(escaped.includes("<b>"), "the second reading is escaped");
  truthy(escaped.includes("&lt;b&gt;&amp;&quot;"), "the escaped second reading is previewed");
}
