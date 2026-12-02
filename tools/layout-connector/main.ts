import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import { z } from "zod";
import { connectPanel } from "./connection";
import { layoutForReview, planLayout } from "./layout";
import { openReviewServer } from "./review";

const address = process.argv[2];
if (!address || process.argv.length !== 3) {
  process.stderr.write("Usage: node build/main.mjs http://panel.local\n");
  process.exit(2);
}
const panel = connectPanel(address);
const review = await openReviewServer(panel);
const server = new McpServer({ name: "espcontrol-layout", version: "0.1.0" });
const reply = (value: Record<string, unknown>) => ({
  content: [{ type: "text" as const, text: JSON.stringify(value) }], structuredContent: value,
});
server.registerTool("read_layout", {
  description: "Read the paired EspControl home screen. Cells are numbered from 1, left to right and top to bottom.",
  annotations: { readOnlyHint: true, openWorldHint: false },
}, async () => {
  const { document } = await panel.snapshot();
  return reply({ panel: panel.address, profile: document.deviceProfile, ...layoutForReview(document) });
});
server.registerTool("draft_layout", {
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
  const before = await panel.snapshot();
  const after = planLayout(before.document, changes);
  return reply({ reviewUrl: review.stage(before, after), ...layoutForReview(after) });
});
await server.connect(new StdioServerTransport());
server.server.onclose = () => review.close();
