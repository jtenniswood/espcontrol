---
title: Arrange an EspControl Dashboard with AI
description: Connect a local AI assistant to an EspControl panel, plan a room dashboard, and preview layout changes before saving them.
---

# Arrange an EspControl Dashboard with AI

Use your existing AI account to help arrange the home screen on an EspControl panel. The local layout connector reads the saved layout and drafts moves or resizes for existing cards. You review a side-by-side preview in your browser and choose when to apply it.

The connector runs on your computer and uses the panel's existing configuration API. AI layout access is off by default. It needs no separate AI API key or firmware build. This is a preview feature. Adding cards, choosing Home Assistant entities, and editing subpages are done in the EspControl editor.

## Before you start

- Use a local [Codex session](https://learn.chatgpt.com/docs/extend/mcp?surface=cli) in the ChatGPT desktop app or another AI client that supports local MCP servers over STDIO.
- Install Node.js 22 or newer and get an EspControl source checkout that includes `tools/layout-connector`. While the feature is in preview, open the [connector branch](https://github.com/jtenniswood/espcontrol/tree/local-layout-connector) and use **Code > Download ZIP**, then extract it.
- Open your [panel's setup page](/features/setup) from the same computer. The panel's firmware must support native configuration reads and writes.
- If you are reworking a dashboard, save a [backup](/settings/system#backup) first.

## Connect your panel

1. Open a terminal in the EspControl source folder and build the connector.

   ```sh
   cd tools/layout-connector
   npm ci
   npm run build
   ```

2. In the ChatGPT desktop app, open **Settings > MCP servers > Add server**. Enter a name such as **EspControl Living Room** and select **STDIO**.
3. Set **Command** to your Node executable. On macOS or Linux, run `command -v node` to find the full path. In PowerShell, run `(Get-Command node).Source`. Add the following arguments separately and in order.
   - The full path to `tools/layout-connector/build/main.mjs` in your EspControl checkout.
   - Your panel's setup address, such as `http://panel.local`. Use your panel's IP address if the `.local` name does not resolve.
4. If your panel uses HTTP basic authentication, give the local MCP server the `ESPCONTROL_HTTP_USERNAME` and `ESPCONTROL_HTTP_PASSWORD` environment variables. Codex can forward variables from the local environment using `env_vars`. Keep credentials out of the chat. [Codex MCP configuration](https://learn.chatgpt.com/docs/extend/mcp?surface=cli#stdio-servers)
5. In the display’s web settings, open **System > AI Layout Access** and switch on **Allow AI layout access**.
6. Save the MCP server entry and restart the AI client when prompted. In a local Codex session, type `/mcp` to check that the server is listed. Ask **“Read the home-screen layout on my EspControl panel.”** Check that the assistant returns the cards you see on that display.

Each connector entry pairs with one panel. Add another named entry with the other panel's address to work on a second display. To turn AI layout access off, switch it off in the display’s web settings. Open drafts can no longer be reviewed or applied, and you can keep using the panel editor.

## Build a room dashboard

1. Decide which controls deserve space. For a living room, try lights, a media player, heating, and a temperature reading. Ask the assistant to suggest which should be easiest to reach.
2. In EspControl's **Layout** tab, open an empty slot and add the [card type](/card-types/) you need. Find the entity ID in Home Assistant under **Settings > Devices & services > Entities**. Confirm the entity belongs to the room and is available.
3. To keep another room's home screen, add a **Subpage** card named **Living Room** and choose **Edit Subpage** to populate it. You can also [copy existing cards](/features/subpages#copying-cards-between-controllers) from another panel.
4. Follow the editor's [apply steps](/features/setup#apply-configuration). Have the assistant read the newly saved home screen before asking it to rearrange any cards.

The layout connector works with the panel's saved cards and does not need a Home Assistant token. If you use a separate Home Assistant integration to look up entities, keep its credentials in that integration's secure storage or your operating system's keychain.

## Draft and apply an edit

Describe the card and the outcome you want.

> Read the current home screen. Make the Lights card two cells wide if it fits, and move the Living Room shortcut into a free cell near the top. Keep the other cards in place. Give me a review link.

1. Open the review link in a browser on the computer running the connector. Compare **Current** and **Proposed**. The preview shows card names, positions and sizes.
2. If the draft fits, select **Apply layout**. To try a different arrangement, ask for a new draft. Each draft starts from the saved layout and replaces the previous review link.
3. Check the physical display. Tap the room shortcut, check that readings load, and try a control you can safely operate to confirm it reaches the intended Home Assistant device.

## If a change does not apply

| What you see | What to check |
| --- | --- |
| The assistant cannot read the layout | Open the panel's setup address from the same computer. Check that **AI Layout Access** is on in the display’s web settings, that the session is local, and that the firmware supports native configuration. If you upgraded from the command-line preview, remove its old enable argument. |
| A move or resize does not fit | Ask for a smaller size or a free cell. The connector keeps neighbouring cards in place. |
| The review page is unavailable | Open the newest link on the computer running the connector. Drafts expire after 15 minutes. |
| The display changed after the draft | Read the layout again and create a fresh draft. The connector checks that the configuration still matches what you reviewed. |
| The panel could not save the layout | Check which layout is active in the panel editor. If needed, try a smaller change and add cards in batches. |
| A saved card does not control the device | Check the entity in Home Assistant and verify that [Home Assistant actions](/getting-started/home-assistant-actions) are enabled for the panel. |
