# EspControl local layout connector

Pair an existing AI client with one EspControl panel on your local network. The
connector uses the panel's native configuration API. The AI account you already
use handles the model calls, and the connector runs on your computer. AI layout
access is off by default for each panel.

This prototype reads the home screen and moves or resizes existing cards.
It shows a side-by-side wireframe on a local review page. Review the draft in
your browser and choose **Apply layout** to save it. Edits are checked against
the panel's current configuration generation and reset session.

## Connect to Codex

Use Node.js 22 or newer. Run this from the EspControl source folder with your
display’s web address or IP.

```sh
npm --prefix tools/layout-connector run setup -- http://panel.local
```

Setup installs and builds the connector, then registers **espdesktop** in
Codex. It uses your installed Codex CLI or fetches the official CLI through
npm. For another display, add `--name espdesktop-office` or another unique name.

Open **System > AI Layout Access** in the display’s web settings and turn on
**Allow AI layout access**. Start a new local Codex session, or restart the client
if the server is missing. Ask the assistant to move or resize an existing
home-screen card, then open the review link to apply it.

## Connect another local MCP client

From this folder, run `npm ci` and `npm run build`. Add a local STDIO server
named **espdesktop** with the full path to Node as the command. Supply the full
path to `build/main.mjs` and your panel URL as separate arguments.

For a panel with basic authentication, set `ESPCONTROL_HTTP_USERNAME` and
`ESPCONTROL_HTTP_PASSWORD` in the local MCP server’s environment.

Switch off **Allow AI layout access** in the display’s web settings to block
reads, drafts and pending approvals. The display address and shared card names
may appear in your assistant’s conversation.

The server offers `espdesktop_read_layout` to read the home screen and
`espdesktop_draft_layout` to preview moves and resizes.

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
