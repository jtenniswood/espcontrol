---
title: Arrange an EspControl Dashboard with AI
description: Connect a local AI assistant to an EspControl panel, plan a room dashboard, and preview layout changes before saving them.
---

# Arrange an EspControl Dashboard with AI

Use your existing AI account to help arrange the home screen on an EspControl panel. Espdesktop reads the saved layout and drafts moves or resizes for existing cards. You review the draft in your browser and choose when to apply it.

AI layout access is off by default.

## Connect your AI assistant

1. Open your display’s web settings and go to **System > MCP Server**. Turn on **Allow AI layout access**.
2. Follow the steps for your client below. Select **Copy URL** and paste it into your client’s MCP settings.
3. Use **espdesktop** as the server name and **Streamable HTTP** if asked for the connection type. On the S3, close the display’s setup tab before testing the connection.

Use a client running on a computer that can open the display’s setup page over your LAN or private VPN. While access is on, any client that can reach an unprotected display can read the layout and propose changes. You approve changes in the browser. Turn off **Allow AI layout access** to block reads and pending review links.

If you previously added a pairing key for this server, remove it from the client’s settings. A display configured with web sign-in still uses its existing username and password.

| AI client | Setup |
| --- | --- |
| Codex in the ChatGPT desktop app, CLI or IDE | [Connect directly](#codex) |
| Claude Code | [Connect directly](#claude-code) |
| GitHub Copilot in VS Code | [Connect directly](#github-copilot-in-vs-code) |
| Cursor | [Connect directly](#cursor) |
| Google Antigravity | [Connect directly](#google-antigravity) |
| ChatGPT on the web or claude.ai | [Use a local client for a private display](#chatgpt-and-claude-on-the-web) |

### Give your AI assistant a setup prompt

The **Setup prompt** in the display’s **MCP Server** panel includes the display’s URL. Select **Copy prompt** to paste it into your AI assistant. You can also paste the prompt below and replace the placeholder yourself.

> Help me connect my EspControl display as an MCP server named espdesktop. The Streamable HTTP URL is [paste the Server URL]. Follow the EspControl AI layout setup guide to add this URL to my AI client’s MCP settings. Once connected, read the home-screen layout and summarize the cards.

When your client connects, look for `espdesktop_read_layout` in its tools or ask it to read the layout and check that it lists cards from your display.

### Codex

In the ChatGPT desktop app, open **Settings > MCP servers > Add server**. Choose **Streamable HTTP**, name the server **espdesktop**, paste the display’s Server URL, then save and restart.

You can also open your personal Codex configuration file, `~/.codex/config.toml` (`%USERPROFILE%\.codex\config.toml` on Windows). Add or update this entry. Replace the example URL, then restart Codex and use a local session.

```toml
[mcp_servers.espdesktop]
url = "http://panel.local/api/v1/espdesktop/mcp"
```

Check the connection with `/mcp`. [Codex MCP configuration](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)

### Claude Code

In the folder where you use Claude Code, merge the entry below into `.mcp.json`. Open Claude Code, approve the project server when prompted, and check it with `/mcp`. [Claude Code MCP configuration](https://code.claude.com/docs/en/mcp)

```json
{
  "mcpServers": {
    "espdesktop": {
      "type": "http",
      "url": "http://panel.local/api/v1/espdesktop/mcp"
    }
  }
}
```

### GitHub Copilot in VS Code

From the Command Palette, open **Chat: Open Customizations > MCP Servers**. Add an **HTTP** server named **espdesktop** using the display’s URL. Choose **Global > Copilot Global**. Start a local Copilot session and look for the server in its tools. [VS Code setup](https://code.visualstudio.com/docs/agent-customization/mcp-servers)

### Cursor

In your personal `~/.cursor/mcp.json`, add an `espdesktop` entry under `mcpServers`. Set `url` to the display’s Server URL, then check the server in **Customize**. [Cursor MCP configuration](https://cursor.com/docs/mcp)

### Google Antigravity

Open the [MCP configuration for your Antigravity client](https://antigravity.google/docs/mcp). In your personal `mcp_config.json`, add an `espdesktop` entry under `mcpServers`. Set `serverUrl` to the display’s Server URL and reload the client.

### ChatGPT and Claude on the web

ChatGPT web custom MCP connections and claude.ai remote connectors run through the provider’s infrastructure. Your display’s private URL works with local clients such as [Codex](#codex) and [Claude Code](#claude-code). [ChatGPT custom MCP requirements](https://help.openai.com/en/articles/12584461-connecting-custom-mcp-servers-in-chatgpt) · [Claude remote connector requirements](https://support.claude.com/en/articles/11175166-get-started-with-custom-connectors-using-remote-mcp)

## Build a room dashboard

1. Decide which controls deserve space. For a living room, try lights, a media player, heating, and a temperature reading. Ask the assistant to suggest which should be easiest to reach.
2. In EspControl's **Layout** tab, open an empty slot and add the [card type](/card-types/) you need. Find the entity ID in Home Assistant under **Settings > Devices & services > Entities**. Confirm the entity belongs to the room and is available.
3. To keep another room's home screen, add a **Subpage** card named **Living Room** and choose **Edit Subpage** to populate it. You can also [copy existing cards](/features/subpages#copying-cards-between-controllers) from another panel.
4. Follow the editor's [apply steps](/features/setup#apply-configuration). Have the assistant read the newly saved home screen before asking it to rearrange any cards.

Espdesktop uses the panel’s saved cards and needs no Home Assistant token. If you use a separate Home Assistant integration to look up entities, keep its credentials in that integration's secure storage or your operating system's keychain.

## Draft and apply an edit

Describe the card and the outcome you want.

> Read the current home screen. Make the Lights card two cells wide if it fits, and move the Living Room shortcut into a free cell near the top. Keep the other cards in place. Give me a review link.

1. Open the review link in your browser. The display’s editor lists the proposed changes.
2. If the draft fits, select **Apply layout**. To try a different arrangement, ask for a new draft. Each draft starts from the saved layout and replaces the previous review link.
3. Check the physical display. Tap the room shortcut, check that readings load, and try a control you can safely operate to confirm it reaches the intended Home Assistant device.

## If a change does not apply

| What you see | What to check |
| --- | --- |
| The assistant cannot read the layout | Open the panel's setup address from the same computer. Check that **Allow AI layout access** is on in the display’s web settings, that the session is local, and that the firmware includes the on-device MCP server. |
| A move or resize does not fit | Ask for a smaller size or a free cell. The editor checks that the proposal fits around neighbouring cards. |
| The review page is unavailable | Open the newest link from a browser that can reach the display. Drafts expire after 15 minutes. |
| The display changed after the draft | Read the layout again and create a fresh draft. The editor checks that the configuration still matches what you reviewed. |
| The panel could not save the layout | Check which layout is active in the panel editor. If needed, try a smaller change and add cards in batches. |
| A saved card does not control the device | Check the entity in Home Assistant and verify that [Home Assistant actions](/getting-started/home-assistant-actions) are enabled for the panel. |
