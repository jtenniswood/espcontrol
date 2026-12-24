"use strict";

const assert = require("node:assert/strict");
const { test } = require("node:test");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");
const { dashboardChoices, energyReading, powerDraft, sensorDraft, suggestFlow } = loadTypescriptTest("src/webserver/model/energy_discovery.ts");

function read(id, unit, device_class, extras = {}) {
  return energyReading({ entity_id: "sensor." + id, domain: "sensor", available: true, unit, device_class, ...extras });
}

test("only live compatible sensors can populate a signed power field", () => {
  const grid = read("grid_power", "kW", "power");
  const home = read("house_load", "W", "power");
  const solar = read("pv_generation", "W");
  const battery = read("battery_power", "W");
  const level = read("battery_soc", "%", "battery");
  const totals = read("solar_generation_today", "kWh", "energy");
  const flow = suggestFlow([grid, home, solar, battery, level, totals]);
  assert.deepEqual(powerDraft(flow), { type: "power", label: "Power", entity: "sensor.house_load",
    options: "solar_entity=sensor.pv_generation,grid_entity=sensor.grid_power,battery_entity=sensor.battery_power,battery_soc_entity=sensor.battery_soc" });
  assert.equal(totals.meter, undefined);
  for (const id of ["grid_import", "grid_export", "battery_charging", "battery_discharge", "grid_l2",
    "battery_to_grid", "solar_peak", "grid_maximum", "solar_forecast", "grid_to_house", "grid_phase_2", "grid_consumption", "grid_production",
    "solar_export", "ev_battery", "solar_pv1", "grid_output"])
    assert.equal(read(id, "W", "power").meter, undefined, id);
  for (const id of ["battery_target_soc", "ev_soc", "car_state_of_charge"])
    assert.equal(read(id, "%", "battery").meter, undefined, id);
  assert.equal(read("solar_efficiency", "%"), undefined);
  assert.equal(read("inverter_efficiency", "%"), undefined);
  assert.equal(read("solar_output", "W", "power").meter, "Solar");
  const ambiguous = suggestFlow([grid, read("grid_power_2", "W"), solar]);
  assert.equal(ambiguous.Grid, null);
  assert.equal(powerDraft(ambiguous).options, "solar_entity=sensor.pv_generation");
});

test("individual cards preserve the source ID, name and measurement period", () => {
  for (const [id, unit, kind, source] of [
    ["water_today", "L", "water", "Water"], ["gas_total", "m³", "gas", "Gas"],
    ["low_carbon", "Wh", "energy", "Carbon"], ["fossil_fuel", "%", null, "Carbon"],
    ["grid_import_total", "kWh", "energy", "Grid"], ["solar_today", "MWh", "energy", "Solar"],
    ["battery_discharge", "Wh", "energy", "Battery"], ["home_month", "kWh", "energy", "Home"],
  ]) {
    const item = read(id, unit, kind, { name: "Reading" });
    assert.equal(item.source, source);
    assert.equal(item.meter, undefined);
    assert.deepEqual(sensorDraft(item), { type: "sensor", sensor: "sensor." + id, label: "Reading", unit });
  }
});

test("unsupported, hidden and disconnected sensors are excluded", () => {
  for (const change of [{ available: false }, { disabled: true }, { hidden: true }, { domain: "input_number" },
    { entity_id: "sensor.grid;bad" }, { unit: null }, { unit: "kWh" }, { unit: "VA" }])
    assert.equal(read("grid", "W", "power", change), undefined);
  assert.equal(read("phone_battery", "%", "battery"), undefined);
  assert.equal(read("tank", "L", "volume"), undefined);
  assert.equal(read("solar", "W", "energy"), undefined);
});

test("Energy dashboard snapshots distinguish counters, zero watts and missing fields", () => {
  const payload = {
    entity_id: "sensor.kitchen_energy_dashboard",
    energy_live: "1,,,,,,15",
    energy_today: "1,13.5,34.7,0.768,15.1,10.5,3.2,94,0.762,277,1.82",
    energy_cost: "1,GBP,2.40,0.93,1.80,1.96",
  };
  const choices = dashboardChoices(payload);
  assert.deepEqual(choices.map(choice => choice.value),
    ["13.50 kWh", "34.70 kWh", "0.77 kWh", "10.50 kWh", "1.47 GBP", "94%", "0.76 kWh", "277 L", "1.82 m³"]);
  assert.equal(choices[2].detail, "Imported today");
  assert.equal(dashboardChoices({ ...payload, energy_live: "1,0,0,0,0,0,15" })[0].value, "0 W");
  assert.deepEqual(dashboardChoices({ ...payload, entity_id: "sensor.a,summary=gas" }), []);
  assert.deepEqual(dashboardChoices({ ...payload, energy_live: "1,12,30", energy_today: "2,2,3",
    energy_cost: "1,GBP,nan,0,,0" }), []);
});
