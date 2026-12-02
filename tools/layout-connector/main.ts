import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import { z } from "zod";
import { connectPanel } from "./connection";
import { layoutForReview, planLayout } from "./layout";
import { openReviewServer } from "./review";

const [address, option, ...extra] = process.argv.slice(2);
const enabled = option === "--enable-layout";
if (!address || (option !== undefined && !enabled) || extra.length > 0) {
  process.stderr.write("Usage: node build/main.mjs http://panel.local [--enable-layout]\n");
  process.exit(2);
}

const server = new McpServer({ name: "espcontrol-layout", version: "0.1.0" }, enabled ? {} : {
  instructions: "AI layout access is off. To opt in for this panel, add --enable-layout to its local MCP server arguments and restart the client.",
});
if (enabled) await registerLayoutTools(server, address);
await server.connect(new StdioServerTransport());

async function registerLayoutTools(server: McpServer, address: string) {
  const panel = connectPanel(address);
  const review = await openReviewServer(panel);
  server.server.onclose = () => review.close();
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
}
