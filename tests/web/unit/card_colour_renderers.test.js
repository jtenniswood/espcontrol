"use strict";

const assert = require("node:assert/strict");
const { test } = require("node:test");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");

function element(value = "") {
  return {
    value, checked: false, style: {}, children: [], listeners: {},
    classList: { add() {}, remove() {}, toggle() {} },
    appendChild(child) { this.children.push(child); },
    replaceChildren(...children) { this.children = children; },
    querySelector() { return null; },
    addEventListener(name, callback) { this.listeners[name] = callback; },
    setCustomValidity() {},
  };
}

function editor() {
  const document = { createElement: () => element() };
  const registry = { definitions: {}, register(type, definition) { this.definitions[type] = definition; } };
  const ui = { renderButtonSettings() {} };
  const fields = { cardBadgeLabelHtml() {}, cardBadgePreview() {} };
  const robot = loadTypescriptTest("src/webserver/application/config_robot_card_options.ts")
    .createConfigRobotCardOptionsFeature();
  const tabs = loadTypescriptTest("src/webserver/application/config_modal_tab_options.ts")
    .createConfigModalTabOptionsFeature({ document, ...ui });
  // Layout is simulated; real option normalizers and card renderers run below.
  tabs.renderModalTabSettings = () => {};
  loadTypescriptTest("src/webserver/cards/vacuum.ts").registerVacuumCardTypes(registry, robot, fields, ui);
  loadTypescriptTest("src/webserver/cards/lawn_mower.ts").registerLawnMowerCardTypes(registry, robot, fields, ui);
  loadTypescriptTest("src/webserver/cards/fan.ts").registerFanCardTypes(registry, tabs, fields, ui);
  const access = loadTypescriptTest("src/webserver/application/config_access_climate_alarm_options.ts")
    .createConfigAccessClimateAlarmOptionsFeature(tabs);
  const confirmation = loadTypescriptTest("src/webserver/application/config_confirmation_options.ts")
    .createConfigConfirmationOptionsFeature(access);
  const lightCards = loadTypescriptTest("src/webserver/cards/light_temperature.ts")
    .registerLightTemperatureCardTypes(registry, tabs, fields, ui);
  loadTypescriptTest("src/webserver/cards/switch.ts").registerSwitchCardTypes(registry, confirmation, lightCards, fields);
  loadTypescriptTest("src/webserver/cards/slider.ts").registerSliderCardTypes(
    registry, tabs, lightCards, fields, { inlineDisclosure: () => element() });
  loadTypescriptTest("src/webserver/cards/action.ts").registerActionCardTypes(
    registry, confirmation, { refreshEntityDatalist() {} }, fields, ui);
  loadTypescriptTest("src/webserver/cards/wifi_qr.ts").registerWifiQrCardTypes(
    registry, tabs, fields, ui, { supported: () => true });
  const webhook = loadTypescriptTest("src/webserver/application/config_webhook_options.ts")
    .createConfigWebhookOptionsFeature();
  loadTypescriptTest("src/webserver/cards/webhook.ts").registerWebhookCardTypes(registry, webhook, fields, ui);
  const saved = {}, inputs = {}, modes = [];
  function field(value = "") { return { field: element(), input: element(value), select: element(value) }; }
  const helpers = {
    idPrefix: "test-",
    saveField(name, value) { saved[name] = value; },
    renderCardModeSelector(_panel, _button, _helpers, metadata) { modes.push(metadata.mode); return field(); },
    renderCardSegmentControl: () => ({ segment: element() }),
    renderCardEntityField: () => field(), entityField: () => field(), renderCardTextField: () => field(),
    renderCardNumberField: () => field("50"), renderCardIconPicker: () => element(),
    renderBasicCardFields() {}, requireField() {}, requireEntityDomain() {},
    disclosureSection: () => ({ panel: element(), section: element() }),
    textField(_label, id, value) { const result = field(value); inputs[id] = result.input; return result; },
    selectField(_label, id, options, value, onChange) {
      const result = field(value);
      result.select.options = options;
      result.select.addEventListener("change", onChange);
      inputs[id] = result.select;
      return result;
    },
    toggleRow(_label, id, checked) { const result = { row: element(), input: element() }; result.input.checked = checked; inputs[id] = result.input; return result; },
  };
  return { registry, document, helpers, saved, inputs, modes, lightCards, webhook };
}

test("reopening robot, fan and cover editors keeps the chosen colour", () => {
  const e = editor();
  const previousDocument = global.document;
  global.document = e.document;
  try {
    for (const [type, sensor] of [
      ["vacuum", "start_stop"], ["lawn_mower", "start_mowing"],
      ...["fan_switch", "fan_speed", "fan_oscillate", "fan_direction", "fan_preset"].map(type => [type, ""]),
      ...["", "tilt", "toggle", "open", "close", "stop", "set_position"].map(mode => ["cover", mode]),
    ]) {
      const button = { type, sensor, entity: "test.entity", icon: "Auto", icon_on: "Auto", options: "old_mode,card_off_color=00BCD4" };
      for (let reopen = 0; reopen < 2; reopen++) {
        e.registry.definitions[type].renderSettings(element(), button, 1, e.helpers);
        assert.equal(button.options, "card_off_color=00BCD4", `${type}/${sensor}`);
      }
    }
  } finally { global.document = previousDocument; }
});

test("cover slider supporting information can be turned off and saved with the card colour", () => {
  const e = editor();
  const previousDocument = global.document;
  global.document = e.document;
  try {
    const button = { type: "cover", sensor: "tilt", entity: "cover.blinds", icon: "Auto", icon_on: "Auto",
      options: "card_off_color=00BCD4" };
    const definition = e.registry.definitions.cover;
    definition.renderSettings(element(), button, 1, e.helpers);
    const control = e.inputs["test-supporting-information"];
    assert.deepEqual(control.options, [["off", "Off"], ["position", "Tilt"]]);
    assert.equal(control.value, "position");
    control.value = "off";
    control.listeners.change.call(control);
    assert.equal(e.saved.options, "card_off_color=00BCD4,label_display=off");
    definition.renderSettings(element(), button, 1, e.helpers);
    assert.equal(e.inputs["test-supporting-information"].value, "off");
    assert(button.options.includes("card_off_color=00BCD4"));
  } finally { global.document = previousDocument; }
});

test("robot and fan mode changes retain the colour in saved options", () => {
  for (const [type, from, to] of [["vacuum", "start_stop", "dock"], ["lawn_mower", "start_mowing", "dock"], ["fan_speed", "", "fan_switch"]]) {
    const e = editor();
    const button = { type, sensor: from, options: "card_off_color=6633B9", icon: "Auto", icon_on: "Auto" };
    e.registry.definitions[type].renderSettings(element(), button, 1, e.helpers);
    e.modes[0].onChange.call({ value: to });
    assert.equal(button.options, "card_off_color=6633B9", type);
    assert.equal(e.saved.options, button.options, type);
  }
});

test("Connect-card normalization and credential edits retain colour and Wi-Fi tabs", () => {
  const e = editor();
  const button = { type: "wifi_qr", options: "ssid64=VGVzdA,pass64=cGFzc3dvcmQ,hidden,wifi_tabs=qr,card_off_color=00BCD4" };
  const definition = e.registry.definitions.wifi_qr;
  definition.normalizeConfig(button);
  assert(button.options.includes("card_off_color=00BCD4"));
  definition.renderSettings(element(), button, 1, e.helpers);
  const beforeTabs = button.options.split(",").filter(part => part.startsWith("wifi_tabs="));
  assert.deepEqual(beforeTabs, ["wifi_tabs=qr"]);
  e.inputs["test-wifi-ssid"].value = "Changed network";
  e.inputs["test-wifi-password"].value = "newpassword";
  e.inputs["test-wifi-ssid"].listeners.change();
  assert(button.options.includes("card_off_color=00BCD4"));
  assert(button.options.includes("ssid64=Q2hhbmdlZCBuZXR3b3Jr"));
  assert(button.options.includes("pass64=bmV3cGFzc3dvcmQ"));
  assert.deepEqual(button.options.split(",").filter(part => part.startsWith("wifi_tabs=")), beforeTabs);
  assert.equal(e.saved.options, button.options);
  definition.normalizeConfig(button);
  assert.equal(button.options, e.saved.options);
});


test("Both Wi-Fi Sharing cards save a portal password only for open networks", () => {
  for (const type of ["wifi_qr", "wifi_qr_card"]) {
    const e = editor();
    const button = { type, options: "ssid64=VGVzdA,pass64=cGFzc3dvcmQ" };
    const definition = e.registry.definitions[type];
    definition.renderSettings(element(), button, 1, e.helpers);
    let security = e.inputs["test-wifi-security"];
    let portal = e.inputs["test-wifi-portal-password"];
    assert.equal(portal.value, "");

    security.value = "open";
    security.listeners.change();
    assert.equal(e.saved.options, "ssid64=VGVzdA,security=open");
    portal.value = "1234";
    portal.listeners.input();
    assert.equal(e.saved.options, "ssid64=VGVzdA,security=open,portal_pass64=MTIzNA");

    definition.renderSettings(element(), button, 1, e.helpers);
    security = e.inputs["test-wifi-security"];
    portal = e.inputs["test-wifi-portal-password"];
    assert.equal(portal.value, "1234");
    assert.equal(e.inputs["test-wifi-password"].value, "");
    security.value = "wpa";
    security.listeners.change();
    assert.equal(e.saved.options, "ssid64=VGVzdA");
    security.value = "open";
    security.listeners.change();
    portal.value = "";
    portal.listeners.input();
    assert.equal(e.saved.options, "ssid64=VGVzdA,security=open");
  }
});

test("Action mode changes keep the colour while clearing obsolete mode options", () => {
  for (const target of ["input_select.select_option", "local"]) {
    const e = editor();
    const button = { type: "action", sensor: "scene.turn_on", entity: "scene.movie", icon: "Flash", options: "state_entity=sensor.old,card_off_color=00BCD4" };
    e.registry.definitions.action.renderSettingsBeforeLabel(element(), button, 1, e.helpers);
    e.modes[0].onChange.call({ value: target });
    assert.equal(button.sensor, target);
    assert.equal(button.options, "card_off_color=00BCD4", target);
    assert.equal(e.saved.options, button.options, target);
    e.registry.definitions.action.renderSettingsBeforeLabel(element(), button, 1, e.helpers);
    assert.equal(button.options, "card_off_color=00BCD4", target + " reopened");
  }
});

test("All Controls keeps default taps and preserves tabs and colour when changed and reopened", () => {
  const e = editor();
  const previousDocument = global.document;
  global.document = e.document;
  try {
    const options = "light_tabs=brightness%7Cpower,card_off_color=FFEC16";
    const button = { type: "light_control", entity: "light.living_room", options: "light_tap=toggle," + options };
    const panel = element();
    e.helpers.renderCardIconPair = () => {};
    const render = () => e.registry.definitions.light_control.renderSettings(panel, button, 1, e.helpers);
    render();
    assert.equal(e.inputs["test-light-tap"], undefined);
    assert.equal(button.options, options);
    const hold = e.inputs["test-light-hold"];
    assert.equal(hold.value, "none");
    assert.deepEqual(hold.options.map(entry => entry[0]), ["none", "toggle", "controls", "brightness", "power"]);
    hold.value = "power";
    hold.listeners.change();
    assert.equal(e.saved.options, "light_hold=power," + options);
    render();
    assert.equal(e.inputs["test-light-hold"].value, "power");
    const reopened = e.inputs["test-light-hold"];
    const tabs = loadTypescriptTest("src/webserver/application/config_modal_tab_options.ts")
      .createConfigModalTabOptionsFeature({ document: e.document, renderButtonSettings() {} });
    const copy = { ...button };
    tabs.setLightControlTabs(copy, ["brightness"]);
    assert.equal(copy.options, "light_tabs=brightness,card_off_color=FFEC16");
    for (const choice of ["controls", "toggle"]) {
      reopened.value = choice;
      reopened.listeners.change();
      assert.equal(e.saved.options, "light_hold=" + choice + "," + options);
      render();
      assert.equal(e.inputs["test-light-hold"].value, choice);
    }
    reopened.value = "none";
    reopened.listeners.change();
    assert.equal(e.saved.options, options);
  } finally {
    global.document = previousDocument;
  }
});

test("Light Switch offers controls and tabs without duplicating its toggle tap", () => {
  const e = editor();
  const button = { type: "light_switch", entity: "light.living_room", options: "supporting_information=status" };
  const render = () => e.registry.definitions.light_switch.renderSettings(element(), button, 1, e.helpers);
  render();
  const hold = e.inputs["test-light-hold"];
  assert.equal(hold.value, "none");
  assert.deepEqual(hold.options.map(entry => entry[0]), ["none", "controls", "power", "brightness", "temperature", "color"]);
  hold.value = "brightness";
  hold.listeners.change();
  assert.equal(e.saved.options, "supporting_information=status,light_hold=brightness");
  render();
  assert.equal(e.inputs["test-light-hold"].value, "brightness");
  hold.value = "none";
  hold.listeners.change();
  assert.equal(e.saved.options, "supporting_information=status");
});

test("Light mode initializers retain the colour across every supported mode", () => {
  const types = ["light_control", "light_switch", "light_brightness", "light_temperature"];
  for (const from of types) for (const target of types) {
    if (from === target) continue;
    const e = editor();
    const button = { type: from, entity: "light.living_room", icon: "Auto", options: "card_off_color=FFEC16" };
    e.lightCards.renderControlTypeField(element(), button, e.helpers);
    e.modes[0].onChange.call({ value: target }, button, e.helpers);
    assert.equal(button.type, target);
    assert.equal(button.options, "card_off_color=FFEC16", from + " -> " + target);
    assert.equal(e.saved.options, button.options);
  }
});

test("Webhook editors preserve colour when reopening and editing or clearing headers", () => {
  for (const method of ["GET", "POST", "DELETE"]) for (const headers of ["", "Content-Type: application/json; X-Test: one,two"]) {
    const e = editor();
    const button = { type: "webhook", sensor: method, entity: "http://panel.test/action", options: "obsolete,card_off_color=00BCD4" };
    e.webhook.setWebhookHeaders(button, headers);
    const definition = e.registry.definitions.webhook;
    for (let reopen = 0; reopen < 2; reopen++) {
      definition.renderSettingsBeforeLabel(element(), button, 1, e.helpers);
      definition.renderSettings(element(), button, 1, e.helpers);
      assert(button.options.includes("card_off_color=00BCD4"), `${method}/${headers}`);
      assert(!button.options.includes("obsolete"));
      assert.equal(e.webhook.webhookHeaders(button), headers);
    }
    for (const edited of ["X-Test: changed,retained", ""]) {
      e.inputs["test-webhook-headers"].value = edited;
      e.inputs["test-webhook-headers"].listeners.change();
      assert(button.options.includes("card_off_color=00BCD4"));
      assert.equal(e.webhook.webhookHeaders(button), edited);
      assert.equal(e.saved.options, button.options);
      definition.renderSettingsBeforeLabel(element(), button, 1, e.helpers);
      definition.renderSettings(element(), button, 1, e.helpers);
      assert.deepEqual(button.options.split(",").sort(), e.saved.options.split(",").sort());
    }
  }
});
