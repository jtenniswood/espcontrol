import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { setTimeout as delay } from "node:timers/promises";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import { aiLayoutAccessEnabled } from "../../src/webserver/model/ai_layout_access";
import { connectPanel } from "./connection";
import { inspectLayout, planLayout } from "./layout";

const [address, slot, position, size] = process.argv.slice(2);
if (!address || !slot || !position || !size) {
  throw new Error("Usage: node build/layout-benchmark.mjs http://test-panel SLOT CELL SIZE");
}
const panel = connectPanel(address);
const original = await panel.snapshot();
assert.ok(aiLayoutAccessEnabled(original.document), "Enable AI Layout Access on the test panel before running the benchmark.");
const jsonDocument = (value: object) => JSON.parse(JSON.stringify(value));
const changes = [{ slot: Number(slot), position: Number(position), size: Number(size) }];
const expected = planLayout(original.document, changes);
const names = [
  "Heap Free Bytes", "Heap Largest Block", "Heap Minimum Free Bytes",
  "PSRAM Free Bytes", "PSRAM Largest Block", "PSRAM Minimum Free Bytes",
];
async function sample(phase: string) {
  const readings: Record<string, number | null> = {};
  for (const name of names) {
    try {
      const credentials = process.env.ESPCONTROL_HTTP_USERNAME === undefined ? {} : {
        Authorization: `Basic ${Buffer.from(`${process.env.ESPCONTROL_HTTP_USERNAME}:${process.env.ESPCONTROL_HTTP_PASSWORD}`).toString("base64")}`,
      };
      const response = await fetch(`${panel.address}/sensor/${encodeURIComponent(`Memory: ${name}`)}`, {
        headers: credentials, redirect: "error", signal: AbortSignal.timeout(3000),
      });
      const { value } = await response.json();
      readings[name] = typeof value === "number" ? value : null;
    } catch {
      readings[name] = null;
    }
  }
  console.log(JSON.stringify({ phase, ...readings }));
}

async function restore() {
  const current = await panel.snapshot();
  if (JSON.stringify(current.document) === JSON.stringify(original.document)) return;
  assert.deepEqual(jsonDocument(current.document), jsonDocument(expected), "Panel changed independently. Leave it as-is.");
  assert.equal(await panel.apply(current, original.document), "saved", "Original layout restoration failed.");
  assert.deepEqual((await panel.snapshot()).document, original.document, "Restoration could not be verified.");
}

function rss(pid: number | null) {
  return pid === null ? null : Number(execFileSync("ps", ["-o", "rss=", "-p", String(pid)], { encoding: "utf8" }).trim());
}

const transport = new StdioClientTransport({ command: process.execPath, args: [fileURLToPath(new URL("./main.mjs", import.meta.url)), address] });
const mcp = new Client({ name: "espcontrol-layout-benchmark", version: "1.0.0" });
const interrupted = new AbortController();
const stop = () => interrupted.abort();
process.once("SIGINT", stop);
process.once("SIGTERM", stop);
const settle = () => delay(65_000, undefined, { signal: interrupted.signal });
try {
  await sample("before direct API save");
  assert.equal(await panel.apply(original, expected), "saved");
  assert.deepEqual(jsonDocument((await panel.snapshot()).document), jsonDocument(expected));
  await sample("direct API save immediate");
  await settle();
  await sample("direct API save settled");
  await restore();
  await settle();
  await sample("restored before MCP start");
  await mcp.connect(transport);
  console.log(JSON.stringify({ phase: "MCP idle", connectorRssKiB: rss(transport.pid) }));
  const listed = await mcp.callTool({ name: "espdesktop_read_layout" });
  const layout = listed.structuredContent;
  assert.ok(layout && typeof layout === "object" && "cards" in layout);
  assert.deepEqual(layout.cards, inspectLayout(original.document).cards);
  const staged = await mcp.callTool({ name: "espdesktop_draft_layout", arguments: { changes } });
  const draft = staged.structuredContent;
  assert.ok(draft && typeof draft === "object" && "reviewUrl" in draft && typeof draft.reviewUrl === "string");
  const reviewUrl = draft.reviewUrl;
  assert.ok(reviewUrl.startsWith("http://127.0.0.1:"));
  const response = await fetch(reviewUrl);
  assert.equal(response.status, 200);
  const action = (await response.text()).match(/<form method="post" action="([^"]+)"/)?.[1];
  assert.ok(action);
  assert.deepEqual((await panel.snapshot()).document, original.document);
  await settle();
  await sample("MCP draft pending approval");
  console.log(JSON.stringify({ phase: "MCP draft", connectorRssKiB: rss(transport.pid) }));
  const origin = new URL(reviewUrl).origin;
  const result = await fetch(origin + action, { method: "POST", headers: { Origin: origin } });
  assert.equal(result.status, 200);
  assert.deepEqual(jsonDocument((await panel.snapshot()).document), jsonDocument(expected));
  await sample("MCP save immediate");
  console.log(JSON.stringify({ phase: "MCP applied", connectorRssKiB: rss(transport.pid) }));
  await settle();
  await sample("MCP save settled");
} finally {
  try {
    await mcp.close();
  } finally {
    await restore();
    await sample("original layout restored");
    process.off("SIGINT", stop);
    process.off("SIGTERM", stop);
  }
}
