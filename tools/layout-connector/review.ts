import { randomUUID } from "node:crypto";
import { createServer } from "node:http";
import type { AddressInfo } from "node:net";
import { aiLayoutAccessEnabled } from "../../src/webserver/model/ai_layout_access";
import { cardSizeDefinition } from "../../src/webserver/model/grid";
import type { NativePanelConfigSnapshot } from "../../src/webserver/features/native_panel_config";
import type { PanelConfigDocument } from "../../src/webserver/model/panel_config";
import type { connectPanel } from "./connection";
import { layoutForReview } from "./layout";

const escape = (value: string) => value.replace(/[&<>"']/g, char =>
  ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[char]!);

function preview(document: PanelConfigDocument) {
  const { cards, cells, columns } = layoutForReview(document);
  const items = cards.map(card => {
    const position = card.position - 1;
    const { colSpan, rowSpan } = cardSizeDefinition(card.size);
    return `<div class="card" style="grid-column:${position % columns + 1}/span ${colSpan};grid-row:${Math.floor(position / columns) + 1}/span ${rowSpan}">${escape(card.label)}<small>Cell ${card.position}</small></div>`;
  });
  return `<div class="grid" style="grid-template-columns:repeat(${columns},1fr);grid-template-rows:repeat(${Math.ceil(cells / columns)},1fr)">${items.join("")}</div>`;
}

function page(title: string, body: string) {
  return `<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>${escape(title)}</title><style>
body{background:#111827;color:#f8fafc;font:16px system-ui;margin:2rem auto;padding:0 1rem;max-width:60rem}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,22rem),1fr));gap:1rem}
.grid{display:grid;gap:5px;min-height:19rem;background:#0b1220;border:1px solid #334155;padding:7px;border-radius:12px}
.card{background:#243956;border-radius:8px;padding:8px;overflow-wrap:anywhere}
small{display:block;color:#c2d2e8;margin-top:.25rem}button{font:inherit;padding:.7rem 1rem;margin-top:1rem;border:0;border-radius:8px;cursor:pointer}
</style><h1>${escape(title)}</h1>${body}</html>`;
}

export async function openReviewServer(panel: ReturnType<typeof connectPanel>) {
  type Draft = { path: string; approval: string; expires: number; before: NativePanelConfigSnapshot; after: PanelConfigDocument };
  let draft: Draft | undefined;
  let origin = "";
  const server = createServer(async (request, response) => {
    const send = (status: number, title: string, body = "") => {
      response.writeHead(status, {
        "Content-Type": "text/html; charset=utf-8", "Cache-Control": "no-store",
        "Content-Security-Policy": "default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'",
        // Keep Origin on same-origin form posts while withholding the draft URL from other sites.
        "Referrer-Policy": "same-origin", "X-Content-Type-Options": "nosniff",
      });
      response.end(page(title, body));
    };
    if (request.headers.host !== new URL(origin).host || !draft || draft.expires < Date.now()) {
      send(404, "Draft unavailable");
      return;
    }
    if (request.method === "GET" && request.url === draft.path) {
      const candidate = draft;
      try {
        const current = await panel.snapshot();
        if (candidate !== draft || candidate.expires < Date.now()) {
          send(404, "Draft unavailable");
        } else if (!aiLayoutAccessEnabled(current.document) || current.etag !== candidate.before.etag) {
          draft = undefined;
          send(409, "Display configuration changed", "<p>Check AI Layout Access in the display web settings, then request a new draft.</p>");
        } else {
          send(200, "Review display layout", `<p>${escape(panel.address)}</p><main><section><h2>Current</h2>${preview(candidate.before.document)}</section><section><h2>Proposed</h2>${preview(candidate.after)}</section></main><form method="post" action="${candidate.path}/${candidate.approval}"><button>Apply layout</button></form>`);
        }
      } catch {
        send(503, "Could not check display configuration");
      }
      return;
    }
    if (request.method !== "POST" || request.headers.origin !== origin || request.url !== `${draft.path}/${draft.approval}`) {
      send(404, "Draft unavailable");
      return;
    }
    const approved = draft;
    draft = undefined;
    try {
      // apply() checks the reviewed document and generation before the conditional save.
      if (!aiLayoutAccessEnabled(approved.before.document)) {
        send(409, "Display configuration changed", "<p>Check AI Layout Access in the display web settings, then request a new draft.</p>");
        return;
      }
      const result = await panel.apply(approved.before, approved.after);
      if (result === "saved") send(200, "Layout saved", "<p>Open the panel editor or check the physical screen to see the result.</p>");
      else if (result === "mirror-failed") send(202, "Layout saved with a compatibility warning", "<p>Check the panel before creating another draft.</p>");
      else if (result === "conflict") send(409, "Display configuration changed", "<p>Check AI Layout Access in the display web settings, then request a new draft.</p>");
      else send(422, "Could not confirm the layout was saved", `<p>Check the panel editor before retrying. Status: ${escape(result)}.</p>`);
    } catch {
      send(503, "Could not confirm the layout was saved", "<p>Check the panel editor before retrying.</p>");
    }
  });
  await new Promise<void>((resolve, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", resolve);
  });
  origin = `http://127.0.0.1:${(server.address() as AddressInfo).port}`;
  return {
    stage(before: NativePanelConfigSnapshot, after: PanelConfigDocument) {
      const path = `/review/${randomUUID()}`;
      draft = { path, approval: randomUUID(), expires: Date.now() + 15 * 60_000, before, after };
      return origin + path;
    },
    close() { server.close(); },
  };
}
