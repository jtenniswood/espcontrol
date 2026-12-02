---
title: Arrange an EspControl Dashboard with AI
description: Connect a local AI assistant to an EspControl panel, plan a room dashboard, and preview layout changes before saving them.
---

# Arrange an EspControl Dashboard with AI

Use your existing AI account to help arrange the home screen on an EspControl panel. Espdesktop reads the saved layout and drafts moves or resizes for existing cards. You review the draft in your browser and choose when to apply it.

AI layout access is off by default. You can run **espdesktop** on the display or use the local connector on your computer. Both use your existing AI service. Adding cards, choosing Home Assistant entities, and editing subpages are done in the EspControl editor.

## Connect your AI assistant

1. Open your display’s web settings and go to **System > MCP Server**. Turn on **Allow AI layout access**.
2. Follow the steps for your client below. For a direct connection, select **Copy URL**, then **Generate key** and **Copy key** as you need each value.
3. Use **espdesktop** as the server name and **Streamable HTTP** if asked for the connection type. Enter the key as the bearer token, or as the value after `Bearer ` in an `Authorization` header. On the S3, close the display’s setup tab before testing the connection.

Use a client running on a computer that can open the display’s setup page over your LAN or private VPN. Keep the key out of chat and shared configuration files. Generating a new key replaces the previous one. Turn off **Allow AI layout access** to block reads and pending review links.

| AI client | Setup |
| --- | --- |
| Codex in the ChatGPT desktop app, CLI or IDE | [Connect directly](#codex) |
| Claude Code | [Connect directly](#claude-code) |
| Claude Desktop | [Use the computer-based connector](#claude-desktop) |
| GitHub Copilot in VS Code | [Connect directly](#github-copilot-in-vs-code) |
| Cursor | [Connect directly](#cursor) |
| Google Antigravity | [Connect directly](#google-antigravity) |
| ChatGPT on the web or claude.ai | [Use a local client for a private display](#chatgpt-and-claude-on-the-web) |

### Give your AI assistant a setup prompt

Select **Copy setup prompt** in the display’s **MCP Server** panel. It fills in the display’s URL. You can also paste the prompt below and replace the placeholder yourself.

> Help me connect my EspControl display as an MCP server named espdesktop. The Streamable HTTP URL is [paste the Server URL]. Follow the EspControl AI layout setup guide for my AI client and tell me where to enter the connection key as a bearer token. I will enter the key myself in the client settings. Once connected, read the home-screen layout and summarize the cards.

When your client connects, look for `espdesktop_read_layout` in its tools or ask it to read the layout and check that it lists cards from your display.

### Codex

Open your personal Codex configuration file, `~/.codex/config.toml` (`%USERPROFILE%\.codex\config.toml` on Windows). Add or update this entry. Replace the example URL and token placeholder in your local file, then restart Codex and use a local session.

```toml
[mcp_servers.espdesktop]
url = "http://panel.local/api/v1/espdesktop/mcp"
http_headers = { Authorization = "Bearer YOUR_CONNECTION_KEY" }
```

If Codex already receives a private `ESPDESKTOP_TOKEN` environment variable, you can use `bearer_token_env_var = "ESPDESKTOP_TOKEN"` in place of `http_headers`. Check the connection with `/mcp`. [Codex MCP configuration](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)

### Claude Code

In the folder where you use Claude Code, merge the entry below into `.mcp.json`. Put your connection key in the `ESPDESKTOP_TOKEN` environment variable of the process that launches Claude Code. Open Claude Code, approve the project server when prompted, and check it with `/mcp`. [Claude Code MCP configuration](https://code.claude.com/docs/en/mcp)

```json
{
  "mcpServers": {
    "espdesktop": {
      "type": "http",
      "url": "http://panel.local/api/v1/espdesktop/mcp",
      "headers": { "Authorization": "Bearer ${ESPDESKTOP_TOKEN}" }
    }
  }
}
```

### Claude Desktop

Build the [computer-based connector](#use-the-local-connector) with Node.js. In Claude Desktop, go to **Settings > Developer > Edit Config**, then add the entry below to `claude_desktop_config.json`. Use the full paths to Node.js and to the connector’s `build/main.mjs`, and use the display’s setup address without `/api/v1/espdesktop/mcp`. Use forward slashes in Windows file paths or escape each backslash. Restart Claude Desktop and check **Connectors** in the composer. This connection uses the local connector and needs no MCP connection key. [Claude Desktop local MCP settings](https://support.claude.com/en/articles/10949351-getting-started-with-local-mcp-servers-on-claude-desktop)

```json
{
  "mcpServers": {
    "espdesktop": {
      "command": "/path/to/node",
      "args": ["/path/to/espcontrol/tools/layout-connector/build/main.mjs", "http://panel.local"]
    }
  }
}
```

### GitHub Copilot in VS Code

From the Command Palette, open **Chat: Open Customizations > MCP Servers**. Add an **HTTP** server named **espdesktop** using the display’s URL. Choose **Global > Copilot Global** and add the `Authorization` header in that server’s settings. Use `Bearer ${ESPDESKTOP_TOKEN}` as its value and set `ESPDESKTOP_TOKEN` in the environment that launches local VS Code. Start a Copilot session and look for the server in its tools. [VS Code setup](https://code.visualstudio.com/docs/agent-customization/mcp-servers) · [Copilot authentication](https://code.visualstudio.com/docs/agents/reference/mcp-configuration#authentication-and-secrets)

### Cursor

In your personal `~/.cursor/mcp.json`, add an `espdesktop` entry under `mcpServers`. Set `url` to the display’s Server URL and `headers` to `{ "Authorization": "Bearer ${env:ESPDESKTOP_TOKEN}" }`. Set `ESPDESKTOP_TOKEN` in the environment that launches local Cursor, then check the server in **Customize**. [Cursor MCP configuration](https://cursor.com/docs/mcp)

### Google Antigravity

Open the [MCP configuration for your Antigravity client](https://antigravity.google/docs/mcp). In your personal `mcp_config.json`, add an `espdesktop` entry under `mcpServers`. Set `serverUrl` to the display’s Server URL and `headers` to `{ "Authorization": "Bearer YOUR_CONNECTION_KEY" }`. Replace the key placeholder in your personal file and reload the client.

### Supply an environment variable

Use this step if your client’s configuration references `ESPDESKTOP_TOKEN`. Copy the key from the display and enter it at the hidden prompt in your own terminal.

**macOS**

```sh
read -rs ESPDESKTOP_TOKEN
export ESPDESKTOP_TOKEN
```

**Windows PowerShell**

```powershell
$env:ESPDESKTOP_TOKEN = [System.Net.NetworkCredential]::new("", (Read-Host "EspControl connection key" -AsSecureString)).Password
```

Then start the local client from that terminal. For example, use `claude`, `code .`, or `cursor .` if your client’s terminal launcher is installed. Quit an existing instance first so the new process receives the variable. A fresh terminal needs the key again.

### ChatGPT and Claude on the web

ChatGPT web custom MCP connections and claude.ai remote connectors run through the provider’s infrastructure. Your display’s private URL works with local clients such as [Codex](#codex), [Claude Code](#claude-code), or the [local Claude Desktop connector](#claude-desktop). [ChatGPT custom MCP requirements](https://help.openai.com/en/articles/12584461-connecting-custom-mcp-servers-in-chatgpt) · [Claude remote connector requirements](https://support.claude.com/en/articles/11175166-get-started-with-custom-connectors-using-remote-mcp)

## Use the local connector

Use this option for Claude Desktop, other clients that need a local STDIO server, or firmware that predates the direct connection.

### Before you start

- Use a local [Codex session](https://learn.chatgpt.com/docs/extend/mcp?surface=cli) in the ChatGPT desktop app or another AI client that supports local MCP servers over STDIO.
- Install Node.js 22 or newer and get an EspControl source checkout that includes `tools/layout-connector`. While the feature is in preview, open the [connector branch](https://github.com/jtenniswood/espcontrol/tree/local-layout-connector) and use **Code > Download ZIP**, then extract it.
- Open your [panel's setup page](/features/setup) from the same computer. The panel's firmware must support native configuration reads and writes.
- If you are reworking a dashboard, save a [backup](/settings/system#backup) first.

### Connect your panel to Codex

1. In the display’s web settings, open **System > MCP Server** and switch on **Allow AI layout access**.
2. Open a terminal in the EspControl source folder. Run this command with your display’s web address or IP.

   ```sh
   npm --prefix tools/layout-connector run setup -- http://panel.local
   ```

   This installs and builds the connector and adds **espdesktop** to your local Codex MCP settings. It uses the Codex CLI on your computer or downloads the official CLI through npm if needed.
3. Start a new local Codex session. Restart the desktop app if the server doesn’t appear. Ask **“Read the home-screen layout through espdesktop.”** Check that the assistant returns the cards you see on that display.

Each entry pairs with one panel. To add another, run the command with its address and a different name, such as `--name espdesktop-office`. To turn AI layout access off, switch it off in the display’s web settings. Open drafts can no longer be reviewed or applied.

### Build and configure the connector manually

In the EspControl source folder, run these commands to build the connector on Windows or macOS.

```sh
npm --prefix tools/layout-connector ci
npm --prefix tools/layout-connector run build
```

Add a local **STDIO** server named **espdesktop**. Set its command to the full path to your Node executable and give it two separate arguments. The first is the full path to `tools/layout-connector/build/main.mjs` in the checkout. The second is the display’s web address.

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
| The assistant cannot read the layout | Open the panel's setup address from the same computer. Check that **Allow AI layout access** is on in the display’s web settings, that the session is local, and that the firmware supports native configuration. If you upgraded from the command-line preview, remove its old enable argument. |
| A move or resize does not fit | Ask for a smaller size or a free cell. The connector keeps neighbouring cards in place. |
| The review page is unavailable | Open the newest link while connected to the display or to the computer running the connector. Drafts expire after 15 minutes. |
| The display changed after the draft | Read the layout again and create a fresh draft. The connector checks that the configuration still matches what you reviewed. |
| The panel could not save the layout | Check which layout is active in the panel editor. If needed, try a smaller change and add cards in batches. |
| A saved card does not control the device | Check the entity in Home Assistant and verify that [Home Assistant actions](/getting-started/home-assistant-actions) are enabled for the panel. |
