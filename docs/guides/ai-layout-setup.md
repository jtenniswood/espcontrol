---
title: Arrange an EspControl Dashboard with AI
description: Connect a local AI assistant to an EspControl panel, plan a room dashboard, and preview layout changes before saving them.
---

# Arrange an EspControl Dashboard with AI

Use your existing AI account to help arrange the home screen on an EspControl panel. The local layout connector reads the saved layout and drafts moves or resizes for existing cards. You review a side-by-side preview in your browser and choose when to apply it.

AI Layout Access is off by default. You can run **espdesktop** on the display or use the local connector on your computer. Both use your existing AI service. Adding cards, choosing Home Assistant entities, and editing subpages are done in the EspControl editor.

## Connect directly to the display

With firmware that includes the on-device server, setup works from a browser on Windows or macOS and requires no Node.js installation.

1. On your display’s setup page, open **System > AI Layout Access** and switch on **Allow AI layout access**.
2. Select **Generate connection key**, then copy the MCP URL and key shown on the page. On the S3, close this tab after copying to free a connection for your AI client.
3. Add a server named **espdesktop** to a local AI client that supports **Streamable HTTP** and a configurable bearer token. Use the displayed URL and key. For Codex, add the following entry in your local MCP configuration and supply the key through the named environment variable.

   ```toml
   [mcp_servers.espdesktop]
   url = "http://panel.local/api/v1/espdesktop/mcp"
   bearer_token_env_var = "ESPDESKTOP_TOKEN"
   ```

4. Ask the assistant to read the home-screen layout. When it drafts a change, open the review link in your browser. The display’s editor checks the proposed positions and sizes and applies the layout when you confirm.

The AI client and browser need a route to the display. Keep the connection on your trusted local network or private VPN and keep the key out of chat. Generating a new key replaces the old one. Switch off **Allow AI layout access** to stop reads and review links.

## Use the local connector

Use the local connector if your AI client supports only STDIO or your display firmware predates the direct connection.

### Before you start

- Use a local [Codex session](https://learn.chatgpt.com/docs/extend/mcp?surface=cli) in the ChatGPT desktop app or another AI client that supports local MCP servers over STDIO.
- Install Node.js 22 or newer and get an EspControl source checkout that includes `tools/layout-connector`. While the feature is in preview, open the [connector branch](https://github.com/jtenniswood/espcontrol/tree/local-layout-connector) and use **Code > Download ZIP**, then extract it.
- Open your [panel's setup page](/features/setup) from the same computer. The panel's firmware must support native configuration reads and writes.
- If you are reworking a dashboard, save a [backup](/settings/system#backup) first.

### Connect your panel to Codex

1. In the display’s web settings, open **System > AI Layout Access** and switch on **Allow AI layout access**.
2. Open a terminal in the EspControl source folder. Run this command with your display’s web address or IP.

   ```sh
   npm --prefix tools/layout-connector run setup -- http://panel.local
   ```

   This installs and builds the connector and adds **espdesktop** to your local Codex MCP settings. It uses the Codex CLI on your computer or downloads the official CLI through npm if needed.
3. Start a new local Codex session. Restart the desktop app if the server doesn’t appear. Ask **“Read the home-screen layout through espdesktop.”** Check that the assistant returns the cards you see on that display.

Each entry pairs with one panel. To add another, run the command with its address and a different name, such as `--name espdesktop-office`. To turn AI layout access off, switch it off in the display’s web settings. Open drafts can no longer be reviewed or applied.

### Connect another local MCP client

Build the connector with `npm ci` and `npm run build` in `tools/layout-connector`. Add a local **STDIO** server named **espdesktop**. Set its command to the full path to your Node executable and give it two separate arguments. The first is the full path to `tools/layout-connector/build/main.mjs` in the checkout. The second is the display’s web address.

If your panel uses HTTP basic authentication, give the local server the `ESPCONTROL_HTTP_USERNAME` and `ESPCONTROL_HTTP_PASSWORD` environment variables. Keep these credentials out of chat. [Codex MCP configuration](https://learn.chatgpt.com/docs/extend/mcp?surface=cli#stdio-servers)

## Build a room dashboard

1. Decide which controls deserve space. For a living room, try lights, a media player, heating, and a temperature reading. Ask the assistant to suggest which should be easiest to reach.
2. In EspControl's **Layout** tab, open an empty slot and add the [card type](/card-types/) you need. Find the entity ID in Home Assistant under **Settings > Devices & services > Entities**. Confirm the entity belongs to the room and is available.
3. To keep another room's home screen, add a **Subpage** card named **Living Room** and choose **Edit Subpage** to populate it. You can also [copy existing cards](/features/subpages#copying-cards-between-controllers) from another panel.
4. Follow the editor's [apply steps](/features/setup#apply-configuration). Have the assistant read the newly saved home screen before asking it to rearrange any cards.

The layout connector works with the panel's saved cards and does not need a Home Assistant token. If you use a separate Home Assistant integration to look up entities, keep its credentials in that integration's secure storage or your operating system's keychain.

## Draft and apply an edit

Describe the card and the outcome you want.

> Read the current home screen. Make the Lights card two cells wide if it fits, and move the Living Room shortcut into a free cell near the top. Keep the other cards in place. Give me a review link.

1. Open the review link in your browser. The display’s editor lists the proposed changes. The computer-based connector shows **Current** and **Proposed** side by side.
2. If the draft fits, select **Apply layout**. To try a different arrangement, ask for a new draft. Each draft starts from the saved layout and replaces the previous review link.
3. Check the physical display. Tap the room shortcut, check that readings load, and try a control you can safely operate to confirm it reaches the intended Home Assistant device.

## If a change does not apply

| What you see | What to check |
| --- | --- |
| The assistant cannot read the layout | Open the panel's setup address from the same computer. Check that **AI Layout Access** is on in the display’s web settings, that the session is local, and that the firmware supports native configuration. If you upgraded from the command-line preview, remove its old enable argument. |
| A move or resize does not fit | Ask for a smaller size or a free cell. The connector keeps neighbouring cards in place. |
| The review page is unavailable | Open the newest link while connected to the display or to the computer running the connector. Drafts expire after 15 minutes. |
| The display changed after the draft | Read the layout again and create a fresh draft. The connector checks that the configuration still matches what you reviewed. |
| The panel could not save the layout | Check which layout is active in the panel editor. If needed, try a smaller change and add cards in batches. |
| A saved card does not control the device | Check the entity in Home Assistant and verify that [Home Assistant actions](/getting-started/home-assistant-actions) are enabled for the panel. |
