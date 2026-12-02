import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";
import { createServer } from "node:http";
import type { AddressInfo } from "node:net";
import { test } from "node:test";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import { decodePanelConfig, encodePanelConfig, type PanelConfigDocument } from "../../src/webserver/model/panel_config";
import { AI_LAYOUT_ACCESS_SETTING } from "../../src/webserver/model/ai_layout_access";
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

test("MCP honors the panel toggle, requires human approval, and rejects stale edits", async () => {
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
    args: [fileURLToPath(new URL("./main.mjs", import.meta.url)), `http://127.0.0.1:${port}`] });
  const client = new Client({ name: "layout-test", version: "1" });
  try {
    await client.connect(transport);
    assert.equal(client.getServerVersion()?.name, "espdesktop");
    const tools = await client.listTools();
    assert.deepEqual(tools.tools.map(tool => tool.name), ["espdesktop_read_layout", "espdesktop_draft_layout"]);
    for (const request of [
      { name: "espdesktop_read_layout" },
      { name: "espdesktop_draft_layout", arguments: { changes } },
    ]) {
      const denied = await client.callTool(request);
      assert.equal(denied.isError, true);
      assert.match(JSON.stringify(denied.content), /AI layout access is off/);
      assert.equal(denied.structuredContent, undefined);
    }
    assert.equal(writes, 0);

    function toggleAccess(enabled: boolean) {
      const settings = { ...document.settings };
      if (enabled) settings[AI_LAYOUT_ACCESS_SETTING] = "1";
      else delete settings[AI_LAYOUT_ACCESS_SETTING];
      document = { ...document, settings };
      version++;
    }
    toggleAccess(true);
    const enabledLayout = document;

    const layout = await client.callTool({ name: "espdesktop_read_layout" });
    assert.doesNotMatch(JSON.stringify(layout), /private-password|private-ssid|private-hook-token/);

    async function draft() {
      const result = await client.callTool({ name: "espdesktop_draft_layout", arguments: { changes } });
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

    const revoked = await draft();
    toggleAccess(false);
    assert.equal((await fetch(revoked, { method: "POST", headers: { Origin: revoked.origin } })).status, 409);
    assert.equal(writes, 0);
    toggleAccess(true);
    const hidden = await draft();
    toggleAccess(false);
    assert.equal((await fetch(new URL("..", hidden))).status, 404);
    const revokedReview = new URL(hidden);
    revokedReview.pathname = revokedReview.pathname.slice(0, revokedReview.pathname.lastIndexOf("/"));
    const held = await fetch(revokedReview);
    assert.equal(held.status, 409);
    assert.doesNotMatch(await held.text(), /Kitchen/);
    toggleAccess(true);
    assert.equal((await fetch(revokedReview)).status, 404);

    const approved = await draft();
    assert.equal((await fetch(approved, { method: "POST", headers: { Origin: approved.origin } })).status, 200);
    assert.equal(writes, 1);
    assert.deepEqual(document, decodePanelConfig(encodePanelConfig(planLayout(enabledLayout, changes))));
    assert.equal((await fetch(approved, { method: "POST", headers: { Origin: approved.origin } })).status, 404);
  } finally {
    await client.close();
    fixture.closeAllConnections();
    await new Promise<void>(resolve => fixture.close(() => resolve()));
  }
});
