---
title: Arrange an EspControl Dashboard with AI
description: Connect a local AI assistant to your EspControl display and arrange controls for a room.
---

# Arrange an EspControl Dashboard with AI

Use **espdesktop** to arrange cards on your display and **Home Assistant** to find the right devices for a room. Use a local AI session that can reach both over your home network or private VPN.

## Connect your AI assistant

1. On your display, open **System > MCP Server** and turn on **Allow AI layout access**. It’s off by default.
2. Select **Copy URL** and add it to your AI client as **espdesktop** using **Streamable HTTP**. On the S3, close the display’s settings tab before testing the connection.
3. Ask your assistant what’s on the display. You can also use **Copy prompt** in the display’s settings for help connecting.

### Choose your AI client

::: details Codex (ChatGPT desktop app, CLI or IDE)

In the ChatGPT desktop app, go to **Settings > MCP servers > Add server**. Choose **Streamable HTTP**, enter the name and URL, then save and restart.

For the CLI or IDE, add this entry to `~/.codex/config.toml` (`%USERPROFILE%\.codex\config.toml` on Windows). Use your display’s URL.

```toml
[mcp_servers.espdesktop]
url = "http://panel.local/api/v1/espdesktop/mcp"
```

Check the connection with `/mcp`. [Codex MCP configuration](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)

:::

::: details Claude Code

Add this entry to your project’s `.mcp.json` using your display’s URL. Approve the server when prompted, then check it with `/mcp`. [Claude Code MCP configuration](https://code.claude.com/docs/en/mcp)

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

:::

::: details GitHub Copilot in VS Code

Open **Chat: Open Customizations > MCP Servers** from the Command Palette. Add an **HTTP** server and save it under **Global > Copilot Global**. [VS Code setup](https://code.visualstudio.com/docs/agent-customization/mcp-servers)

:::

::: details Cursor

In your personal `~/.cursor/mcp.json`, add an `espdesktop` entry under `mcpServers`. Set `url` to the display’s Server URL, then check the server in **Customize**. [Cursor MCP configuration](https://cursor.com/docs/mcp)

:::

::: details Google Antigravity

Open the [MCP configuration for your Antigravity client](https://antigravity.google/docs/mcp). In your personal `mcp_config.json`, add an `espdesktop` entry under `mcpServers`. Set `serverUrl` to the display’s Server URL and reload the client.

:::

::: details ChatGPT on the web

For a display on your local network, use a local Codex session. [ChatGPT custom MCP requirements](https://help.openai.com/en/articles/12584461-connecting-custom-mcp-servers-in-chatgpt)

:::

::: details Claude on the web

For a display on your local network, use a local Claude Code session. [Claude remote connector requirements](https://support.claude.com/en/articles/11175166-get-started-with-custom-connectors-using-remote-mcp)

:::

## Connect Home Assistant for room and entity information

1. In Home Assistant, go to **Settings > System > AI** and enable **Model Context Protocol**. If it’s missing, add the integration under **Settings > Devices & services**. [Home Assistant MCP setup](https://www.home-assistant.io/integrations/mcp_server/#configuration)
2. Select **Configure** next to **Main URL**. Turn off **Expose all AI tools**, choose **Device control**, and turn on **Read-only**. Save and copy the **Main URL**, which ends in `/api/mcp`. [MCP options](https://www.home-assistant.io/integrations/mcp_server/#configuration-options)
3. In the same AI client, add the URL as a second **Streamable HTTP** server named **homeassistant**. Sign in when prompted. [Home Assistant client examples](https://www.home-assistant.io/integrations/mcp_server/#client-configuration)
4. Assign your devices to [areas](https://www.home-assistant.io/docs/organizing/areas/) such as Living Room, and make the relevant entities available to **Assist** under **Settings > Voice assistants > Expose**. [Entity exposure](https://www.home-assistant.io/voice_control/voice_remote_expose_devices/#exposing-entities-from-the-expose-tab)

## Build a room dashboard

> Set up this display to show controls for the living room.

> Make the Lights card wider.

If your assistant gives you a review link, open it and select **Apply layout** when you’re ready. For a missing card, use the display’s **Layout** tab to add it with the verified Home Assistant entity ID. [Card types](/card-types/)

## Troubleshooting

- **Display connection fails.** Check **Allow AI layout access**, confirm the display’s web page opens from your computer, and use a local AI session. If you saved a pairing key on an older build, remove it from your client’s settings.
- **A device is missing.** Check its Home Assistant area and Assist exposure. Find its exact entity ID under **Settings > Devices & services > Entities**.
- **A review link expired or the layout changed.** Ask the assistant to read the layout and suggest the changes again.
