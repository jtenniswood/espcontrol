# EspControl local layout connector

Pair an existing AI client with one EspControl panel on your local network. The
connector uses the panel's native configuration API. The AI account you already
use handles the model calls, and the connector runs on your computer. AI layout
access is off by default for each panel.

This prototype reads the home screen and moves or resizes existing cards.
It shows a side-by-side wireframe on a local review page. Review the draft in
your browser and choose **Apply layout** to save it. Edits are checked against
the panel's current configuration generation and reset session.

## Connect a local client

1. Use Node.js 22 or newer. From `tools/layout-connector`, run `npm ci` and then
   `npm run build`.
2. In your client, add a local MCP server using the **STDIO** transport. Set the
   command to the absolute path to your Node executable. Supply these arguments
   separately, in this order.
   - The absolute path to `tools/layout-connector/build/main.mjs`.
   - Your panel HTTP or HTTPS address.
3. If the panel uses basic authentication, set `ESPCONTROL_HTTP_USERNAME` and
   `ESPCONTROL_HTTP_PASSWORD` in the local server's environment.
4. In the display’s web settings, open **System > AI Layout Access** and turn on **Allow AI layout access**.
5. Ask the assistant to move a visible card into a free cell or resize it.
   Follow the review link on the same computer and apply the draft if it fits.

Codex can use a local MCP server. Use a locally running session and a panel
with native configuration read/write support. Switch off **Allow AI layout access** in the display’s web settings to block reads, drafts and pending approvals. The display address and shared
card names may appear in your assistant's conversation.

## Test

From `tools/layout-connector`, run `npm test` for the loopback integration tests. They
exercise the actual MCP transport, grid placement, browser approval, and
generation and reset-session conflict handling, and the display’s opt-in toggle.

Run the paired resource comparison only on a test panel with **AI Layout Access** enabled. It temporarily
changes an existing card, applies the same draft through both paths, and
restores the original configuration with a generation check. Use an edit
that fits without displacing another card. Avoid editing the panel during
the run. For example, this shrinks slot 1 at cell 1 to a 1×1 card:

```sh
node build/benchmark.mjs http://test-panel.local 1 1 1
```

The baseline calls the same save client as the panel editor. The second pass
goes through MCP and the browser approval endpoint. Each save is verified with
a configuration readback. Free bytes, largest block, and the since-boot minimum
are collected for internal heap and PSRAM where the panel exposes them. These
sensors update about once a minute, so the readings cannot resolve a transient
save-time peak above the existing low-water marks. Connector RSS is sampled on
the host with `ps` and reported in KiB.
