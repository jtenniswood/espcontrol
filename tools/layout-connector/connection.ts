import { NativePanelConfigClient, type NativePanelConfigSnapshot } from "../../src/webserver/features/native_panel_config";
import { ResetSession } from "../../src/webserver/api/reset_session";
import { PageTransferConflict } from "../../src/webserver/model/page_card_transfer";
import type { PanelConfigDocument } from "../../src/webserver/model/panel_config";

export function connectPanel(address: string) {
  const panel = new URL(address);
  if (!["http:", "https:"].includes(panel.protocol) || panel.username || panel.password ||
      panel.pathname !== "/" || panel.search || panel.hash) {
    throw new Error("Use the panel's HTTP or HTTPS address without credentials or a path.");
  }
  const username = process.env.ESPCONTROL_HTTP_USERNAME;
  const password = process.env.ESPCONTROL_HTTP_PASSWORD;
  if ((username === undefined) !== (password === undefined)) {
    throw new Error("Set both ESPCONTROL_HTTP_USERNAME and ESPCONTROL_HTTP_PASSWORD for authenticated panels.");
  }
  const transport: typeof fetch = (path, request) => {
    const headers = new Headers(request?.headers);
    if (username !== undefined) {
      headers.set("Authorization", `Basic ${Buffer.from(`${username}:${password}`).toString("base64")}`);
    }
    return fetch(new URL(String(path), panel), { ...request, headers,
      redirect: "error", signal: AbortSignal.timeout(10_000),
    });
  };
  const sessions = new WeakMap<NativePanelConfigSnapshot, ResetSession>();
  let approved: NativePanelConfigSnapshot | undefined;
  const client = new NativePanelConfigClient(async (path, request) => {
    if (request?.method !== "PUT") return transport(path, { cache: "no-store", headers: new Headers(request?.headers) });
    const session = approved && sessions.get(approved);
    if (!session || request.headers?.["If-Match"] !== approved?.etag) {
      throw new PageTransferConflict("The display configuration changed after review.");
    }
    const response = await session.fetch(path, { method: "PUT", headers: new Headers(request.headers),
      body: request.body ? Buffer.from(request.body) : null });
    if (response.status === 428) throw new PageTransferConflict("The display setup session expired.");
    return response;
  });
  let profile: string | undefined;
  return {
    address: panel.origin,
    async snapshot() {
      const session = new ResetSession(transport);
      if ((await session.discover())?.pending) throw new Error("The panel is resetting. Try again after it restarts.");
      if (!profile) {
        const document = await client.readDocument();
        if (typeof document === "string") throw new Error("The panel's native configuration API is unavailable.");
        profile = document.deviceProfile;
      }
      const snapshot = await client.readSnapshot(profile);
      if (!snapshot) throw new Error("The panel's native configuration API is unavailable.");
      sessions.set(snapshot, session);
      return snapshot;
    },
    async apply(before: NativePanelConfigSnapshot, after: PanelConfigDocument) {
      if (approved) throw new Error("A layout is already being applied.");
      approved = before;
      try {
        return await client.save(current => {
          if (JSON.stringify(current) !== JSON.stringify(before.document))
            throw new PageTransferConflict("The display configuration changed after review.");
          return after;
        });
      } finally {
        approved = undefined;
      }
    },
  };
}
