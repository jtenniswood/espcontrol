import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";
import { createServer } from "node:http";
import type { AddressInfo } from "node:net";
import { test } from "node:test";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import { decodePanelConfig, encodePanelConfig, type PanelConfigDocument } from "../../src/webserver/model/panel_config";
import { planLayout } from "./layout";

const original: PanelConfigDocument = {
  deviceProfile: "guition-esp32-s3-4848s040",
  buttons: { 1: ";<Kitchen>;;;;;switch;;", 2: "private-password;private-ssid;;;;;wifi_qr;;", 3: "https://example.test/private-hook-token;;;;;;webhook;;" },
  subpages: { 1: "unchanged" },
  settings: { button_order: "1,,,2,3,,,,,12", screen_rotation: "90" },
};
const changes = [{ slot: 1, position: 2, size: 3 }];
test("planning uses the panel grid and preserves inactive cells", () => {
  assert.deepEqual(planLayout(original, changes), {
    ...original, settings: { ...original.settings, button_order: ",1w,,2,3,,,,,12" },
  });
  assert.throws(() => planLayout(original, [{ slot: 1, position: 4 }]), /does not fit/);
  assert.throws(() => planLayout(original, [{ slot: 2, position: 4, size: 3 }]), /Wi-Fi/);
});

test("MCP layout access is off by default and makes no panel requests", async () => {
  let requests = 0;
  const fixture = createServer((_request, response) => {
    requests++;
    response.writeHead(403).end();
  });
  await new Promise<void>(resolve => fixture.listen(0, "127.0.0.1", resolve));
  const port = (fixture.address() as AddressInfo).port;
  const transport = new StdioClientTransport({ command: process.execPath,
    args: [fileURLToPath(new URL("./main.mjs", import.meta.url)), `http://127.0.0.1:${port}`] });
  const client = new Client({ name: "layout-default-test", version: "1" });
  try {
    await client.connect(transport);
    assert.match(client.getInstructions() ?? "", /AI layout access is off/);
    assert.equal(client.getServerCapabilities()?.tools, undefined);
    await assert.rejects(client.callTool({ name: "read_layout" }));
    await assert.rejects(client.callTool({ name: "draft_layout", arguments: { changes } }));
    assert.equal(requests, 0);
  } finally {
    await client.close();
    fixture.closeAllConnections();
    await new Promise<void>(resolve => fixture.close(() => resolve()));
  }
});

test("MCP previews locally, requires human approval, and rejects stale edits", async () => {
  let document = original;
  let version = 1;
  let writes = 0;
  let epoch = 1;
  const fixture = createServer(async (request, response) => {
    if (request.url === "/api/v1/capabilities") {
      response.end(JSON.stringify({ api: { version: 1 }, reset: { status: "/api/v1/reset", modes: ["customization"] },
        configuration: { read: true, write: true, document_versions: [1] } }));
      return;
    }
    if (request.url === "/api/v1/reset") {
      response.end(JSON.stringify({ epoch, pending: false, modes: ["customization"] }));
      return;
    }
    assert.equal(request.url, "/api/v1/config");
    if (request.method === "PUT") {
      if (request.headers["x-espcontrol-epoch"] !== String(epoch)) {
        response.writeHead(428).end();
        return;
      }
      writes++;
      assert.equal(request.headers["if-match"], `"${version}"`);
      const chunks = [];
      for await (const chunk of request) chunks.push(chunk);
      document = decodePanelConfig(Buffer.concat(chunks));
      version++;
      response.writeHead(204).end();
      return;
    }
    response.setHeader("ETag", `"${version}"`);
    response.end(encodePanelConfig(document));
  });
  await new Promise<void>(resolve => fixture.listen(0, "127.0.0.1", resolve));
  const port = (fixture.address() as AddressInfo).port;
  const transport = new StdioClientTransport({ command: process.execPath,
    args: [fileURLToPath(new URL("./main.mjs", import.meta.url)), `http://127.0.0.1:${port}`, "--enable-layout"] });
  const client = new Client({ name: "layout-test", version: "1" });
  try {
    await client.connect(transport);
    const tools = await client.listTools();
    assert.deepEqual(tools.tools.map(tool => tool.name), ["read_layout", "draft_layout"]);
    const layout = await client.callTool({ name: "read_layout" });
    assert.doesNotMatch(JSON.stringify(layout), /private-password|private-ssid|private-hook-token/);

    async function draft() {
      const result = await client.callTool({ name: "draft_layout", arguments: { changes } });
      const data = result.structuredContent;
      assert.ok(data && typeof data === "object" && "reviewUrl" in data && typeof data.reviewUrl === "string");
      const url = new URL(data.reviewUrl);
      const response = await fetch(url);
      assert.equal(response.headers.get("Referrer-Policy"), "same-origin");
      const review = await response.text();
      assert.match(review, /&lt;Kitchen&gt;/);
      assert.doesNotMatch(review, /private-ssid|private-password|private-hook-token/);
      const match = review.match(/<form method="post" action="([^"]+)"/);
      const action = match?.[1];
      assert.ok(action);
      return new URL(action, url);
    }
    const stale = await draft();
    assert.equal(writes, 0);
    assert.equal((await fetch(stale)).status, 404);
    assert.equal((await fetch(stale, { method: "POST", headers: { Origin: "https://example.com" } })).status, 404);
    version++;
    assert.equal((await fetch(stale, { method: "POST", headers: { Origin: stale.origin } })).status, 409);
    assert.equal(writes, 0);

    const resetDraft = await draft();
    epoch++;
    assert.equal((await fetch(resetDraft, { method: "POST", headers: { Origin: resetDraft.origin } })).status, 409);
    assert.equal(writes, 0);

    const approved = await draft();
    assert.equal((await fetch(approved, { method: "POST", headers: { Origin: approved.origin } })).status, 200);
    assert.equal(writes, 1);
    assert.deepEqual(document, decodePanelConfig(encodePanelConfig(planLayout(original, changes))));
    assert.equal((await fetch(approved, { method: "POST", headers: { Origin: approved.origin } })).status, 404);
  } finally {
    await client.close();
    fixture.closeAllConnections();
    await new Promise<void>(resolve => fixture.close(() => resolve()));
  }
});
