import { parseBindingRepair, planBindingRepair } from "../../src/webserver/model/binding_repair";
import { decodePanelPageDocument, encodePanelPageDocument } from "../../src/webserver/model/panel_config_conversion";
import { decodeNativeV2, NativeV2Kind as K } from "../../src/webserver/model/panel_config_v2";

function check(value: unknown, message: string): asserts value {
  if (!value) throw new Error(message);
}

function rejects(run: () => unknown, pattern: RegExp) {
  try { run(); } catch (error) {
    check(error instanceof Error && pattern.test(error.message), `Unexpected error: ${error}`);
    return;
  }
  throw new Error("Expected the repair to be rejected");
}

export function runBindingRepairTests() {
  const document = {
    deviceProfile: "test",
    buttons: { 1: ";Heating;;;;;subpage", 2: "~sensor.old,Root", 3: "sensor.old;Legacy" },
    subpages: { 1: "~B,1|G,,Upstairs", 33: "~B,2|,sensor.old,Temp%2C%20hall,,,sensor.old|,sensor.old,Sibling" },
    settings: { button_order: "1,2,3", other: "persistent" },
  };
  const bytes = encodePanelPageDocument(document);
  const graph = decodeNativeV2(bytes);
  const targetPage = graph.find((r) => r.kind === K.Page && r.id && r.first !== 0)!;
  const targetCard = graph.find((r) => r.kind === K.Card && r.first === targetPage.id && r.second === 1)!;
  const data = {
    version: 1, generation: 11, page: targetPage.id, card: targetCard.id, slot: 1,
    field: "sensor", entity_id: "sensor.old", replacement: "sensor.new", mac_suffix: null,
  };
  const plan = planBindingRepair(bytes, parseBindingRepair(JSON.stringify(data)));
  check(plan.path === "Home → Heating → Upstairs → Temp, hall", "Preview identifies the exact nested card");
  const output = decodePanelPageDocument(plan.bytes);
  check(output.subpages[33] === document.subpages[33].replace(",,,sensor.old", ",,,sensor.new"),
    "Only the nested card's sensor changed, with the original label encoding retained");
  check(output.subpages[1] === document.subpages[1], "Parent page is unchanged");
  check(JSON.stringify(output.buttons) === JSON.stringify(document.buttons), "Home cards are unchanged");
  check(JSON.stringify(output.settings) === JSON.stringify(document.settings), "Settings are unchanged");
  const nextGraph = decodeNativeV2(plan.bytes);
  for (const record of graph.filter((r) => r.kind === K.Card && r.id !== targetCard.id)) {
    check(JSON.stringify(nextGraph.find((r) => r.kind === K.Card && r.id === record.id)) === JSON.stringify(record),
      "Each untouched card keeps its exact record and ID");
  }

  for (const slot of [2, 3]) {
    const repair = parseBindingRepair(JSON.stringify({ ...data, page: 0, card: slot, slot, field: "entity" }));
    const output = decodePanelPageDocument(planBindingRepair(bytes, repair).bytes);
    check(output.buttons[slot] === document.buttons[slot as 2 | 3].replace("sensor.old", "sensor.new"),
      "Repairs both compact and legacy home-card bindings");
  }
  const legacy = encodePanelPageDocument({
    deviceProfile: "test", buttons: { 1: ";Room;;;;;subpage" },
    subpages: { 1: "legacy|sensor.old:Legacy:Auto:Auto:sensor.old" }, settings: {},
  });
  const legacyRepair = parseBindingRepair(JSON.stringify({ ...data, page: 1, card: 33 }));
  const legacyOutput = decodePanelPageDocument(planBindingRepair(legacy, legacyRepair).bytes);
  check(legacyOutput.subpages[1] === "legacy|sensor.old:Legacy:Auto:Auto:sensor.new",
    "Repairs legacy room cards without reserializing other fields");

  const onlyBinding = encodePanelPageDocument({
    deviceProfile: "test", buttons: { 1: "sensor.old;Legacy" }, subpages: {}, settings: {},
  });
  const uniqueRepair = parseBindingRepair(JSON.stringify({ ...data, page: 0, card: 1, field: "entity" }));
  const uniqueGraph = decodeNativeV2(planBindingRepair(onlyBinding, uniqueRepair).bytes);
  check(uniqueGraph.length === decodeNativeV2(onlyBinding).length, "Replaces orphaned dictionary entries");
  check(!uniqueGraph.some((r) => r.kind === K.String && r.text.includes("sensor.old")), "Old unique references are removed");
  rejects(() => planBindingRepair(bytes, { ...parseBindingRepair(JSON.stringify(data)), slot: 2 }), /saved binding changed/);
  rejects(() => planBindingRepair(plan.bytes, parseBindingRepair(JSON.stringify(data))), /saved binding changed/);
  rejects(() => parseBindingRepair(JSON.stringify({ ...data, replacement: "switch.wrong_domain" })), /link is invalid/);
  rejects(() => parseBindingRepair(JSON.stringify({ ...data, mac_suffix: "wrong" })), /link is invalid/);
}
