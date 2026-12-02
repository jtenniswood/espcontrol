import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import { z } from "zod";
import { aiLayoutAccessEnabled } from "../../src/webserver/model/ai_layout_access";
import { connectPanel } from "./connection";
import { layoutForReview, planLayout } from "./layout";
import { openReviewServer } from "./review";

const [address, ...extra] = process.argv.slice(2);
if (!address || extra.length > 0) {
  process.stderr.write("Usage: node build/main.mjs http://panel.local\n");
  process.exit(2);
}

const panel = connectPanel(address);
const server = new McpServer({ name: "espdesktop", version: "0.1.0" });
let review: ReturnType<typeof openReviewServer> | undefined;
server.server.onclose = () => { void review?.then(listener => listener.close(), () => {}); };
const reply = (value: Record<string, unknown>) => ({
  content: [{ type: "text" as const, text: JSON.stringify(value) }], structuredContent: value,
});

async function readEnabledSnapshot() {
  const snapshot = await panel.snapshot();
  if (!aiLayoutAccessEnabled(snapshot.document)) {
    throw new Error("AI layout access is off. Enable it in the display’s System > AI Layout Access web settings.");
  }
  return snapshot;
}

server.registerTool("espdesktop_read_layout", {
  description: "Read the paired EspControl home screen when AI layout access is enabled. Cells are numbered from 1, left to right and top to bottom.",
  annotations: { readOnlyHint: true, openWorldHint: false },
}, async () => {
  const { document } = await readEnabledSnapshot();
  return reply({ panel: panel.address, profile: document.deviceProfile, ...layoutForReview(document) });
});

server.registerTool("espdesktop_draft_layout", {
  description: "Move or resize existing home-screen cards in order without writing to the display. Give the user the local review link to inspect and apply in their browser. A newer draft replaces the previous one. Start from the saved layout each time.",
  inputSchema: {
    changes: z.array(z.strictObject({
      slot: z.number().int().min(1).max(32),
      position: z.number().int().min(1).max(32),
      size: z.number().int().min(1).max(7).optional(),
    })).min(1).max(32),
  },
  annotations: { destructiveHint: false, openWorldHint: false },
}, async ({ changes }) => {
  const before = await readEnabledSnapshot();
  const after = planLayout(before.document, changes);
  review ??= openReviewServer(panel);
  return reply({ reviewUrl: (await review).stage(before, after), ...layoutForReview(after) });
});

await server.connect(new StdioServerTransport());
