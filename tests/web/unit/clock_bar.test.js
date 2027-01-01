const assert = require("node:assert/strict");
const { test } = require("node:test");
const { loadTypeScriptModule } = require("../../../scripts/load_typescript_module.js");
const model = loadTypeScriptModule("src/webserver/model/clock_bar.ts");
const { placeClockBarItems } = loadTypeScriptModule("src/webserver/model/clock_bar_layout.ts");
function item(type = "temperature", group = "left", existing = []) { return model.createClockBarElement(type, group, existing); }

test("clock bar round trips duplicate sensor types and preserves empty layouts", () => {
  const first = item(); first.entity = "sensor.room_temperature";
  const second = item("temperature", "right", [first]); second.source = "local"; second.entity = "room_temp";
  const value = { version: 1, items: [first, second] };
  assert.deepEqual(model.parseClockBarLayout(JSON.stringify(value)), value);
  assert.deepEqual(model.parseClockBarLayout('{"version":1,"items":[]}'), { version: 1, items: [] });
  assert.equal(model.parseClockBarLayout(""), null);
});
test("clock bar parsing works without the ES2022 Object.hasOwn API", () => {
  const original = Object.getOwnPropertyDescriptor(Object, "hasOwn");
  Object.defineProperty(Object, "hasOwn", { ...original, value: undefined });
  try {
    const layout = { version: 1, items: [item()] };
    assert.deepEqual(model.parseClockBarLayout(JSON.stringify(layout)), layout);
    for (const type of ["toString", "constructor", "__proto__"])
      assert.throws(() => model.parseClockBarLayout({ version: 1, items: [{ ...layout.items[0], type }] }));
  } finally {
    Object.defineProperty(Object, "hasOwn", original);
  }
});
test("clock bar rejects unsupported versions, duplicate IDs, unknown types and invalid formatting", () => {
  const first = item();
  for (const value of ["{", { version: 2, items: [] }, { version: 1, items: [first, first] },
    ...[{ type: "toString" }, { group: "bottom" }, { source: "other" }, { precision: 9 }, { label: "x".repeat(33) }].map(change => ({ version: 1, items: [{ ...first, ...change }] }))]) {
    assert.throws(() => model.parseClockBarLayout(value));
  }
});
test("prominence round trips for every clock bar type and remains optional", () => {
  for (const type of Object.keys(model.CLOCK_BAR_CATALOG)) {
    const element = item(type);
    for (const variant of [element, { ...element, prominence: "normal" }, { ...element, prominence: "subtle" }]) {
      const layout = { version: 1, items: [variant] };
      assert.deepEqual(model.parseClockBarLayout(JSON.stringify(layout)), layout);
    }
    assert.throws(() => model.parseClockBarLayout({ version: 1, items: [{ ...element, prominence: "faint" }] }));
  }
});
test("sensor icons are optional, survive round trips and reject malformed or unknown choices", () => {
  const sensor = item(); sensor.icon = "Thermometer";
  const value = { version: 1, items: [sensor] };
  assert.deepEqual(model.parseClockBarLayout(JSON.stringify(value)), value);
  assert.equal(model.parseClockBarLayout({ version: 1, items: [{ ...sensor, icon: "" }] }).items[0].icon, "");
  const legacy = item();
  assert.deepEqual(model.parseClockBarLayout({ version: 1, items: [legacy] }).items[0], legacy);
  for (const icon of [null, 42, "Unknown Icon", "x".repeat(49), "Thermometer\0"])
    assert.throws(() => model.parseClockBarLayout({ version: 1, items: [{ ...sensor, icon }] }));
  const duplicate = { ...sensor, id: "copy" };
  const moved = model.moveClockBarElement({ version: 1, items: [sensor, duplicate] }, duplicate.id, "right");
  assert.equal(moved.items.find(i => i.id === duplicate.id).icon, "Thermometer");
});
test("moving elements inserts within and between groups without losing duplicate types", () => {
  const a = item(), b = item("humidity", "left", [a]), c = item("network", "right", [a, b]);
  let layout = model.moveClockBarElement({ version: 1, items: [a, b, c] }, b.id, "right", c.id);
  assert.deepEqual(layout.items.filter(i => i.group === "right").map(i => i.id), [b.id, c.id]);
  layout = model.moveClockBarElement(layout, c.id, "right", b.id);
  assert.deepEqual(layout.items.filter(i => i.group === "right").map(i => i.id), [c.id, b.id]);
  assert.equal(layout.items.length, 3);
});
test("dropping in the current position preserves the layout without a device write", () => {
  const a = item(), b = item("time", "middle", [a]), c = item("humidity", "left", [a, b]);
  const layout = { version: 1, items: [a, b, c] };
  assert.equal(model.moveClockBarElement(layout, a.id, "left", c.id), layout);
  assert.equal(model.moveClockBarElement(layout, b.id, "middle"), layout);
  assert.equal(model.moveClockBarElement(layout, c.id, "left", c.id), layout);
});
test("middle stays at the bar midpoint with unequal outer groups", () => {
  const result = placeClockBarItems([{ id: "a", group: "left", width: 100 }, { id: "b", group: "middle", width: 60 }, { id: "c", group: "right", width: 40 }], 400, 8);
  assert.equal(result.items.find(i => i.id === "b").x, 170);
});
test("overflow drops middle then inner left and right elements; title displaces left", () => {
  const input = [{ id: "a", group: "left", width: 70 }, { id: "b", group: "middle", width: 60 }, { id: "c", group: "right", width: 40 }];
  assert.deepEqual(placeClockBarItems(input, 120, 8).items.map(i => i.id), ["a", "c"]);
  assert.deepEqual(placeClockBarItems(input, 180, 8).items.map(i => i.id), ["a", "c"]);
  const titled = placeClockBarItems(input, 120, 8, 110);
  assert.deepEqual(titled.items.map(i => i.id), ["c"]);
  assert.equal(titled.titleWidth, 72);
  assert.equal(placeClockBarItems(input, 20, 8).items.length, 0);
});
test("layout never overlaps or crosses the bar across device sizes and title lengths", () => {
  for (const width of [0, 20, 80, 240, 468, 788, 1012, 1188]) {
    for (const title of [0, 40, 300, 1500]) {
      const input = Array.from({ length: 12 }, (_, i) => ({ id: String(i), group: ["left", "middle", "right"][i % 3], width: 24 + i * 9 }));
      const result = placeClockBarItems(input, width, 6, title);
      const ordered = result.items.toSorted((a, b) => a.x - b.x);
      let end = result.titleWidth;
      for (const item of ordered) { assert(item.x >= end, JSON.stringify({ width, title, result })); assert(item.x + item.width <= width); end = item.x + item.width; }
    }
  }
});

test("backups retain editable and deliberately empty clock bars and reject malformed layouts", () => {
  const { normalizeBackupPanelSettings } = loadTypeScriptModule("src/webserver/model/settings.ts");
  const layout = { version: 1, items: [item("humidity")] };
  const current = { clockFormatOptions: ["12h", "24h"], clockFormat: "24h", updateFrequencyOptions: ["Daily"], updateFrequency: "Daily", screenRotationOptions: ["0"], ntpDefaults: ["pool.ntp.org", "time.nist.gov", "time.google.com"] };
  assert.deepEqual(normalizeBackupPanelSettings({ clock_bar_layout: layout }, current).clockBarLayout, layout);
  assert.deepEqual(normalizeBackupPanelSettings({ clock_bar_layout: { version: 1, items: [] } }, current).clockBarLayout, { version: 1, items: [] });
  assert.equal(normalizeBackupPanelSettings({}, current).clockBarLayout, null);
  assert.throws(() => normalizeBackupPanelSettings({ clock_bar_layout: { version: 2, items: [] } }, current));
  const many = [];
  for (let i = 0; i < 13; i++) many.push(item("temperature", "left", many));
  assert.throws(() => model.parseClockBarLayout({ version: 1, items: many }));
});

test("clock bar discovery only requests the endpoint when firmware advertises it", async () => {
  const { loadEditableClockBarLayout } = loadTypeScriptModule("src/webserver/application/clock_bar_post_api.ts");
  const urls = [];
  const result = await loadEditableClockBarLayout(async url => { urls.push(url); return new Response('{"api":{"version":1}}'); });
  assert.equal(result, undefined);
  assert.deepEqual(urls, ["/api/v1/capabilities"]);
});
test("clock bar discovery retries startup responses and reads the saved layout", async () => {
  const { loadEditableClockBarLayout } = loadTypeScriptModule("src/webserver/application/clock_bar_post_api.ts");
  let calls = 0; const delays = [];
  const responses = [new Response("Starting", { status: 503 }), new Response('{"clock_bar":{"version":1}}'), new Response("Starting", { status: 503 }), new Response('{"clock_bar":{"version":1}}'), new Response('{"version":1,"items":[]}')];
  const result = await loadEditableClockBarLayout(async () => responses[calls++], async ms => { delays.push(ms); });
  assert.deepEqual(result, { layout: { version: 1, items: [] }, dateSupported: false, datePartsSupported: false, dateWeekdaySupported: false });
  assert.deepEqual(delays, [2000, 2000]);
});
test("clock bar discovery reads the advertised Date support and layout", async () => {
  const { loadEditableClockBarLayout } = loadTypeScriptModule("src/webserver/application/clock_bar_post_api.ts");
  const date = item("date", "middle");
  const layout = { version: 1, items: [date] };
  const loadWithSupport = clock_bar => loadEditableClockBarLayout(async url => new Response(JSON.stringify(
    url.endsWith("/capabilities") ? { clock_bar } : layout,
  )));
  const support = { version: 1, date: true, date_parts: true };
  const result = await loadWithSupport(support);
  assert.deepEqual(result, { layout, dateSupported: true, datePartsSupported: true, dateWeekdaySupported: false });
  assert.deepEqual(await loadWithSupport({ ...support, date_weekday: true }), { ...result, dateWeekdaySupported: true });
  assert.deepEqual(model.parseClockBarLayout(result.layout), layout);
  assert.equal(model.isClockBarSensor(date.type), false);
});
test("custom date details round trip and invalidate stale live readings", () => {
  const { clockBarPreviewReading, parseClockBarPreview } = loadTypeScriptModule("src/webserver/model/clock_bar_layout.ts");
  const date = item("date", "middle");
  const layout = { version: 1, items: [{ ...date, dateParts: ["year", "month", "day", "weekday"] }] };
  assert.deepEqual(model.parseClockBarLayout(JSON.stringify(layout)), layout);
  const live = parseClockBarPreview({ layout: JSON.stringify(layout), screen_width: 480,
    readings: [{ width: 75, text: "2026 Dec 18 Fri" }] });
  assert.equal(clockBarPreviewReading(live, layout.items[0]).text, "2026 Dec 18 Fri");
  assert.equal(clockBarPreviewReading(live, date), undefined);
  assert.equal(clockBarPreviewReading(live, { ...date, dateParts: ["month", "year", "day", "weekday"] }), undefined);
  for (const dateParts of [[], ["weekday", "weekday"], ["hour"], "year", [null], Array(1)])
    assert.throws(() => model.parseClockBarLayout({ version: 1, items: [{ ...date, dateParts }] }));
  assert.throws(() => model.parseClockBarLayout({ version: 1, items: [{ ...item(), dateParts: ["day"] }] }));
});

test("clock bar discovery stops after bounded startup retries and does not retry auth failures", async () => {
  const { loadEditableClockBarLayout } = loadTypeScriptModule("src/webserver/application/clock_bar_post_api.ts");
  let calls = 0;
  await assert.rejects(() => loadEditableClockBarLayout(async () => { calls++; return new Response("Starting", { status: 503 }); }, async () => {}));
  assert.equal(calls, 4);
  calls = 0;
  await assert.rejects(() => loadEditableClockBarLayout(async () => { calls++; return new Response("Authenticate", { status: 401 }); }));
  assert.equal(calls, 1);
});
test("clock bar discovery distinguishes unsupported firmware from failed layout reads", async () => {
  const { loadEditableClockBarLayout } = loadTypeScriptModule("src/webserver/application/clock_bar_post_api.ts");
  assert.equal(await loadEditableClockBarLayout(async () => new Response("Not found", { status: 404 })), undefined);
  for (const status of [401, 404, 500]) {
    let calls = 0;
    await assert.rejects(() => loadEditableClockBarLayout(async () => ++calls === 1
      ? new Response('{"clock_bar":{"version":1}}') : new Response("Failed", { status })));
    assert.equal(calls, 2);
  }
  for (const body of ["null", "[]", "not JSON"])
    await assert.rejects(() => loadEditableClockBarLayout(async () => new Response(body)));
});

test("date previews use panel-local days and compact translated month and weekday names", () => {
  const { clockDateValues } = loadTypeScriptModule("src/webserver/model/date_locale.ts");
  const { DATE_LOCALES } = loadTypeScriptModule("src/webserver/generated/date_locales.ts");
  const parts = new Intl.DateTimeFormat("en-US", {
    timeZone: "Europe/Berlin", day: "numeric", month: "numeric", year: "numeric",
  }).formatToParts(new Date("2027-05-03T22:01:00Z"));
  assert.deepEqual(clockDateValues(parts, "de"), { day: "4.", month: "Mai", year: "2027", weekday: "Di" });
  assert.deepEqual(clockDateValues(parts, "unknown"), { day: "4", month: "May", year: "2027", weekday: "Tue" });
  assert.equal(clockDateValues([], "de"), undefined);
  for (const code of Object.keys(DATE_LOCALES)) {
    const date = clockDateValues(parts, code);
    assert.equal(date.day, ["cs", "da", "de", "fi", "hu", "nb", "sk", "sl"].includes(code) ? "4." : "4", code);
    assert.equal(DATE_LOCALES[code].months.length, 12, code);
    assert.equal(DATE_LOCALES[code].weekdays.length, 7, code);
    assert.ok(date.month && date.weekday, code);
  }
});

test("German Time & Date card shows the period at panel midnight", () => {
  const { createConfigDateTimeOptionsFeature } = loadTypeScriptModule("src/webserver/application/config_date_time_options.ts");
  const options = createConfigDateTimeOptionsFeature({
    state: { language: "de", timezone: "Europe/Berlin" },
    now: () => new Date("2026-12-31T23:01:00Z"),
    effectiveTimezoneOption: value => value, timezoneId: value => value,
    monthNameForIndex: index => ["Januar"][index],
  });
  assert.deepEqual(options.dateTimeCardDateParts(), { day: "1.", month: "Januar" });
});
