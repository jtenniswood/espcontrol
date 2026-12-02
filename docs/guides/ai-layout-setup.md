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

### Choose your AI client

::: details Codex (ChatGPT desktop app, CLI or IDE)

In the ChatGPT desktop app, open **Settings > MCP servers > Add server**. Choose **Streamable HTTP**, name the server **espdesktop**, paste the display’s Server URL, then save and restart.

You can also open your personal Codex configuration file, `~/.codex/config.toml` (`%USERPROFILE%\.codex\config.toml` on Windows). Add or update this entry. Replace the example URL, then restart Codex and use a local session.

```toml
[mcp_servers.espdesktop]
url = "http://panel.local/api/v1/espdesktop/mcp"
```

Check the connection with `/mcp`. [Codex MCP configuration](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)

:::

::: details Claude Code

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

:::

::: details GitHub Copilot in VS Code

From the Command Palette, open **Chat: Open Customizations > MCP Servers**. Add an **HTTP** server named **espdesktop** using the display’s URL. Choose **Global > Copilot Global**. Start a local Copilot session and look for the server in its tools. [VS Code setup](https://code.visualstudio.com/docs/agent-customization/mcp-servers)

:::

::: details Cursor

In your personal `~/.cursor/mcp.json`, add an `espdesktop` entry under `mcpServers`. Set `url` to the display’s Server URL, then check the server in **Customize**. [Cursor MCP configuration](https://cursor.com/docs/mcp)

:::

::: details Google Antigravity

Open the [MCP configuration for your Antigravity client](https://antigravity.google/docs/mcp). In your personal `mcp_config.json`, add an `espdesktop` entry under `mcpServers`. Set `serverUrl` to the display’s Server URL and reload the client.

:::

::: details ChatGPT on the web

ChatGPT web custom MCP connections run through OpenAI’s infrastructure. Use Codex in a local session to connect to a display on a private network. [ChatGPT custom MCP requirements](https://help.openai.com/en/articles/12584461-connecting-custom-mcp-servers-in-chatgpt)

:::

::: details Claude on the web

Claude web connectors run through Anthropic’s infrastructure. Use Claude Code in a local session to connect to a display on a private network. [Claude remote connector requirements](https://support.claude.com/en/articles/11175166-get-started-with-custom-connectors-using-remote-mcp)

:::

### Give your AI assistant a setup prompt

The **Setup prompt** in the display’s **MCP Server** panel includes the display’s URL. Select **Copy prompt** to paste it into your AI assistant. You can also paste the prompt below and replace the placeholder yourself.

> Help me connect my EspControl display as an MCP server named espdesktop. The Streamable HTTP URL is [paste the Server URL]. Follow the EspControl AI layout setup guide to add this URL to my AI client’s MCP settings. Once connected, read the home-screen layout and summarize the cards.

When your client connects, look for `espdesktop_read_layout` in its tools or ask it to read the layout and check that it lists cards from your display.

## Connect Home Assistant for room and entity information

Connect Home Assistant as a second MCP server in the same AI client. Home Assistant gives the assistant room names and information about devices and entities. **espdesktop** gives it the display’s saved cards and lets it draft moves or resizes.

1. In Home Assistant, open **Settings > System > AI**. Enable **Model Context Protocol** if prompted. You can also add the integration from **Settings > Devices & services > Add Integration**. [Home Assistant MCP setup](https://www.home-assistant.io/integrations/mcp_server/#configuration)
2. On the **AI** page, select **Configure** next to **Main URL**. Turn off **Expose all AI tools**, select **Device control** only, and enable **Read-only**. Copy the **Main URL** after saving. It ends in `/api/mcp`. The read-only setting applies to this URL. [Home Assistant MCP options](https://www.home-assistant.io/integrations/mcp_server/#configuration-options)
3. Assign devices or individual entities to the [Home Assistant areas](https://www.home-assistant.io/docs/organizing/areas/) you want to use, such as **Living Room** or **Office**. Under **Settings > Voice assistants > Expose**, make the relevant entities available to **Assist**. [Expose entities to Assist](https://www.home-assistant.io/voice_control/voice_remote_expose_devices/#exposing-entities-from-the-expose-tab)
4. In the AI client that already has **espdesktop**, add another **Streamable HTTP** server named **homeassistant**. Paste Home Assistant’s **Main URL** and sign in to Home Assistant when the client opens its browser authorization flow. For Codex, you can also run the command below with your own URL. [Home Assistant client examples](https://www.home-assistant.io/integrations/mcp_server/#client-configuration)

   ```sh
   codex mcp add homeassistant --url http://homeassistant.local:8123/api/mcp
   ```

Use a local AI session that can reach both addresses. Ask it to list the available entities in a room you recognize to verify the connection. If a device is missing, check its area assignment and Assist exposure. If the assistant can see a friendly name but can’t verify its entity ID, look up the ID in **Settings > Devices & services > Entities** before adding the card.

## Build a room dashboard

Ask your assistant to look up a room in Home Assistant and compare it with what’s already on the display.

> Use Home Assistant to find the lights, media player, heating, and temperature sensor in the Living Room area. List the matching entities and any IDs you can verify. Use espdesktop to read my display’s saved home screen. Suggest which existing cards to move or resize, draft those changes, and give me the review link. List any missing cards separately so I can add them in the editor.

1. For any missing card, open an empty slot in EspControl’s **Layout** tab, select the [card type](/card-types/), and enter the verified entity ID.
2. To keep another room’s home screen, add a **Subpage** card named **Living Room** and choose **Edit Subpage** to populate it. You can also [copy existing cards](/features/subpages#copying-cards-between-controllers) from another panel.
3. Follow the editor’s [apply steps](/features/setup#apply-configuration). Have the assistant read the newly saved home screen before asking it for another draft.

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
| The assistant can’t find a room’s devices | Check the devices’ Home Assistant area assignments and expose the relevant entities to Assist. |
| A move or resize does not fit | Ask for a smaller size or a free cell. The editor checks that the proposal fits around neighbouring cards. |
| The review page is unavailable | Open the newest link from a browser that can reach the display. Drafts expire after 15 minutes. |
| The display changed after the draft | Read the layout again and create a fresh draft. The editor checks that the configuration still matches what you reviewed. |
| The panel could not save the layout | Check which layout is active in the panel editor. If needed, try a smaller change and add cards in batches. |
| A saved card does not control the device | Check the entity in Home Assistant and verify that [Home Assistant actions](/getting-started/home-assistant-actions) are enabled for the panel. |
