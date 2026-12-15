import { createConfigSensorOptionsFeature } from "../../src/webserver/application/config_sensor_options";

function equal<T>(actual: T, expected: T, message: string): void {
  if (actual !== expected) throw new Error(`${message}: expected ${String(expected)}, received ${String(actual)}`);
}

function truthy(actual: any, message: string): void {
  if (!actual) throw new Error(message);
}

function falsy(actual: any, message: string): void {
  if (actual) throw new Error(`${message}: received ${String(actual)}`);
}

// A numeric Sensor card may name a second entity in its options; the firmware only
// draws it for the variants that keep a large number, so the setup page must keep
// and clear the option by the same rule.
export function runSensorSecondaryEntityTests(): void {
  // Only cardLargeNumbersSupported() reaches the registry, and this test does not.
  const options = createConfigSensorOptionsFeature({ definitions: {} } as any);
  const reading = "secondary_entity=sensor.room_humidity";

  equal(options.normalizeSensorOptions(reading, ""), reading, "numeric cards keep the second entity");
  equal(options.normalizeSensorOptions(reading, "0"), reading, "precision 0 keeps the second entity");
  equal(options.normalizeSensorOptions(reading, "2"), reading, "precision 2 keeps the second entity");
  equal(options.normalizeSensorOptions(reading, "icon"), "", "icon mode drops the second entity");
  equal(options.normalizeSensorOptions(reading, "text"), "", "text mode drops the second entity");
  equal(options.normalizeSensorOptions(reading, "time"), "", "time mode drops the second entity");

  const coloured = options.normalizeSensorOptions("secondary_entity=sensor.room_humidity,card_off_color=112233", "");
  truthy(coloured.includes("secondary_entity=sensor.room_humidity"), "colours keep the second entity");
  truthy(coloured.includes("card_off_color=112233"), "the second entity keeps card colours");

  // Switching the card to a text mode clears the reading, and it stays cleared.
  const card: any = {
    entity: "sensor.room",
    label: "Room",
    icon: "Auto",
    icon_on: "Auto",
    sensor: "sensor.room",
    unit: "°C",
    type: "sensor",
    precision: "",
    options: reading,
  };
  options.sensorCardModeController().selectDisplayMode(card, "text");
  falsy(card.options.includes("secondary_entity"), "text mode clears the second entity from the card");
  options.sensorCardModeController().selectDisplayMode(card, "numeric");
  falsy(card.options.includes("secondary_entity"), "a cleared second entity stays cleared");
  equal(card.options, "", "the numeric card keeps no stale options");
}

// The second reading carries its own unit and rounding, and both follow the
// second entity: without one there is nothing for them to describe.
export function runSensorSecondaryReadingOptionTests(): void {
  const options = createConfigSensorOptionsFeature({ definitions: {} } as any);
  const reading = "secondary_entity=sensor.room_humidity,secondary_unit=%25,secondary_precision=1";

  equal(options.normalizeSensorOptions(reading, ""), reading, "numeric cards keep the reading's unit and precision");
  equal(options.normalizeSensorOptions(reading, "2"), reading, "precision 2 keeps the reading's unit and precision");
  equal(options.normalizeSensorOptions(reading, "icon"), "", "icon mode drops the reading's unit and precision");
  equal(options.normalizeSensorOptions(reading, "text"), "", "text mode drops the reading's unit and precision");
  equal(options.normalizeSensorOptions(reading, "time"), "", "time mode drops the reading's unit and precision");

  const colours = options.normalizeSensorOptions(reading + ",card_off_color=112233", "");
  truthy(colours.includes("card_off_color=112233"), "the reading's options keep card colours");
  truthy(colours.includes("secondary_unit=%25"), "the reading keeps its encoded unit");

  const orphaned = options.normalizeSensorOptions("secondary_unit=%25,secondary_precision=2", "");
  equal(orphaned, "", "a reading unit without an entity is dropped");

  const unreported = options.normalizeSensorOptions(
    "secondary_entity=sensor.room_humidity,secondary_precision=as-reported", "");
  equal(unreported, "secondary_entity=sensor.room_humidity", "an unknown precision falls back to the reported value");

  const asReported = options.normalizeSensorOptions("secondary_entity=sensor.room_humidity,secondary_precision=", "");
  equal(asReported, "secondary_entity=sensor.room_humidity", "an empty precision keeps the reported value");
}
