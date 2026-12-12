"use strict";

const { test } = require("node:test");
const assert = require("node:assert/strict");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");

const { createEntityCatalogClient, UnsupportedEntityCatalogProtocolError } = loadTypescriptTest("src/webserver/application/entity_catalog.ts");

function response(status, body) {
  return {
    status,
    ok: status >= 200 && status < 300,
    json: async () => body,
  };
}

test("entity catalog accepts pending responses and follows pagination", async () => {
  const requests = [];
  const pages = [
    response(500, { status: "pending", request_id: 41 }),
    response(200, {
      protocol_version: 1,
      entities: [{ entity_id: "light.kitchen", name: "Kitchen Lights" }],
      next_cursor: 1,
    }),
    response(200, { status: "pending", request_id: 42 }),
    response(200, {
      protocol_version: 1,
      entities: [{ entity_id: "light.office", name: "Office Lights" }],
      next_cursor: null,
    }),
  ];
  const client = createEntityCatalogClient(undefined, async (url) => {
    requests.push(String(url));
    return pages.shift();
  });

  const records = await client.search("light", ["light"]);

  assert.deepEqual(records.map((record) => record.entity_id), ["light.kitchen", "light.office"]);
  assert.match(requests[0], /field=light/);
  assert.match(requests[0], /limit=25/);
  assert.match(requests[2], /cursor=1/);
});

test("entity catalog sends area, device and visibility filters", async () => {
  const requests = [];
  const client = createEntityCatalogClient(undefined, async (url) => {
    requests.push(String(url));
    if (requests.length % 2 === 1) return response(200, { status: "pending", request_id: 7 });
    return response(200, { protocol_version: 1, entities: [], next_cursor: null });
  });

  await client.search("", ["sensor", "binary_sensor", "text_sensor"], {
    area: "Kitchen",
    deviceId: "device-1",
    includeHidden: true,
    includeDisabled: true,
  });

  assert.match(requests[0], /field=sensor/);
  assert.match(requests[0], /area=Kitchen/);
  assert.match(requests[0], /device_id=device-1/);
  assert.match(requests[0], /include_hidden=1/);
  assert.match(requests[0], /include_disabled=1/);
});

test("entity catalog exposes a meaningful transport error", async () => {
  const client = createEntityCatalogClient(undefined, async () => response(503, {
    error: "Home Assistant is not ready",
  }));

  await assert.rejects(
    client.search("light", ["light"]),
    /Home Assistant is not ready/,
  );
});

test("entity catalog consumes the pinned integration pagination fixture", async () => {
  const fixture = require("../../../product/ha_catalog/fixtures/catalog-v1.json");
  const pages = fixture.searches.slice(0, 2);
  let index = 0;
  const requests = [];
  const client = createEntityCatalogClient(undefined, async (url) => {
    requests.push(String(url));
    if (!String(url).includes("request_id=")) return response(200, { status: "pending", request_id: 1 });
    const page = pages[index++];
    return response(200, { protocol_version: 1, entities: page.entities, next_cursor: page.next_cursor });
  });
  assert.deepEqual(await client.search("", ["light"]), pages.flatMap((page) => page.entities));
  assert.match(requests[2], /cursor=1/);
});

test("entity catalog rejects unsupported protocols and malformed pagination", async () => {
  for (const page of [
    { protocol_version: 99, entities: [], next_cursor: null },
    { protocol_version: 1, entities: [], next_cursor: 0 },
    { protocol_version: 1, entities: [], next_cursor: -1 },
    { protocol_version: 1, entities: [], next_cursor: 10001 },
    { protocol_version: 1, entities: [], next_cursor: "1" },
    { protocol_version: 1, entities: [] },
  ]) {
    const client = createEntityCatalogClient(undefined, async (url) =>
      String(url).includes("request_id=") ? response(200, page) : response(200, { status: "pending", request_id: 1 }));
    await assert.rejects(
      client.search(""),
      page.protocol_version === 99 ? UnsupportedEntityCatalogProtocolError : /invalid pagination/,
    );
  }
});

test("entity catalog can fetch the page at the highest supported cursor", async (t) => {
  t.mock.timers.enable({ apis: ["setTimeout"] });
  const pageSize = 25;
  const lastCursor = 10000;
  let requestedCursor = -1;
  const client = createEntityCatalogClient(undefined, async (url) => {
    const params = new URL(url, "http://panel.local").searchParams;
    if (!params.has("request_id")) {
      requestedCursor = Number(params.get("cursor"));
      return response(200, { status: "pending", request_id: 1 });
    }
    return response(200, {
      protocol_version: 1,
      entities: Array.from({ length: pageSize }, (_, offset) => ({
        entity_id: `sensor.test_${requestedCursor + offset}`,
      })),
      next_cursor: requestedCursor === lastCursor ? null : requestedCursor + pageSize,
    });
  });

  const search = client.search("test", ["sensor"]);
  for (let cursor = 0; cursor <= lastCursor; cursor += pageSize) {
    await new Promise(setImmediate);
    t.mock.timers.tick(100);
  }
  const records = await search;
  assert.equal(requestedCursor, lastCursor);
  assert.equal(records.length, lastCursor + pageSize);
});

test("cancelling a browse drains the current page and skips the next one", async () => {
  const controller = new AbortController();
  const requests = [];
  const client = createEntityCatalogClient(undefined, async (url) => {
    requests.push(url);
    if (requests.length === 1) return response(200, { status: "pending", request_id: 14 });
    return response(200, { protocol_version: 1, entities: [{ entity_id: "light.first" }], next_cursor: 25 });
  });
  await assert.rejects(client.search("", ["light"], {
    signal: controller.signal,
    onPage: records => {
      assert.equal(records[0].entity_id, "light.first");
      controller.abort();
    },
  }), { name: "AbortError" });
  assert.equal(requests.length, 2);
  assert.match(requests[0], /query=&field=light/);
  assert.match(requests[1], /request_id=14/);
});

test("one page resolves without fetching the next and the cursor can be resumed for the same room", async () => {
  const requests = [];
  const client = createEntityCatalogClient(undefined, async (url) => {
    const params = new URL(url, "http://panel").searchParams;
    if (!params.has("request_id")) {
      requests.push(params);
      return response(202, { request_id: requests.length });
    }
    const first = params.get("request_id") === "1";
    return response(200, { protocol_version: 1,
      entities: [{ entity_id: first ? "light.first" : "light.next" }],
      next_cursor: first ? 25 : null });
  });

  const first = await client.searchPage("light", ["light"], { area: "Kitchen" });
  assert.equal(requests.length, 1);
  assert.equal(first.entities[0].entity_id, "light.first");
  const next = await client.searchPage("light", ["light"], { area: "Kitchen" }, first.next_cursor);
  assert.equal(requests[1].get("area"), "Kitchen");
  assert.equal(requests[1].get("cursor"), "25");
  assert.equal(next.entities[0].entity_id, "light.next");
  assert.equal(next.next_cursor, null);
});

test("room lookup shares one request and does not filter with an older companion", async () => {
  for (const room of ["Kitchen", null, undefined]) {
    const calls = [];
    const client = createEntityCatalogClient(undefined, async (url) => {
      calls.push(String(url));
      return calls.length === 1
        ? response(200, { status: "pending", request_id: 5 })
        : response(200, { protocol_version: 1, entities: [], next_cursor: null, panel_area: room });
    });
    const [first, second] = await Promise.all([client.panelRoom(), client.panelRoom()]);
    assert.equal(first, room ?? null);
    assert.equal(second, first);
    assert.equal(await client.panelRoom(), first);
    assert.equal(calls.length, 2);
    assert.match(calls[0], /field=panel_room&limit=1/);
    assert.doesNotMatch(calls[0], /device_id=/);
  }
});
