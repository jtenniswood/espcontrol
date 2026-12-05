import { parseBindingRepair, planBindingRepair } from "../model/binding_repair";
import type { ApplicationContext } from "./application_context";

const representation = { "X-Panel-Config-Version": "2" };
const maxDocumentBytes = 512 * 1024;
const changed = "The saved layout changed. Run Check panel bindings again in Home Assistant.";

export async function reviewBindingRepair(context: ApplicationContext, fragment: string): Promise<void> {
  const { document, window, fetch } = context.dom;
  const url = new URL(window.location.href);
  url.hash = "";
  window.history.replaceState(null, "", url);

  const dialog = document.createElement("dialog");
  const title = document.createElement("h2");
  title.textContent = "Review binding repair";
  dialog.setAttribute("aria-label", title.textContent);
  const details = document.createElement("p");
  const status = document.createElement("p");
  status.setAttribute("role", "status");
  status.textContent = "Reading the saved panel layout…";
  const apply = document.createElement("button");
  apply.textContent = "Apply replacement";
  apply.disabled = true;
  const close = document.createElement("button");
  close.textContent = "Close";
  close.autofocus = true;
  const reload = () => window.location.replace(url.href);
  let saving = false;
  let saved = false;
  close.addEventListener("click", () => dialog.close());
  dialog.addEventListener("cancel", (event) => {
    if (saving) event.preventDefault();
  });
  dialog.addEventListener("close", () => {
    dialog.remove();
    if (saved) reload();
  });
  dialog.append(title, details, status, apply, close);
  document.body.append(dialog);
  dialog.showModal();

  try {
    const repair = parseBindingRepair(fragment);
    const etag = `"v2-${repair.generation}"`;
    const request = { cache: "no-store", credentials: "same-origin", redirect: "error" } as const;
    const readSnapshot = async () => {
      if (repair.mac_suffix !== null) {
        const identity = await fetch("/api/v1/identity", request);
        if (!identity.ok) throw new Error("The panel could not confirm its identity. Sign in and reopen the repair link.");
        const { mac_suffix } = await identity.json();
        if (typeof mac_suffix !== "string" || mac_suffix.toLowerCase() !== repair.mac_suffix.toLowerCase()) {
          throw new Error("This repair link points to a different panel.");
        }
      }
      const response = await fetch("/api/v1/config", { ...request, headers: representation });
      if (!response.ok || response.headers.get("X-Panel-Config-Version") !== "2") {
        throw new Error("The saved layout could not be read. Check that the panel is signed in and supports binding repairs.");
      }
      if (response.headers.get("ETag") !== etag) throw new Error(changed);
      if (Number(response.headers.get("Content-Length")) > maxDocumentBytes) {
        throw new Error("The saved layout is too large to review.");
      }
      const bytes = new Uint8Array(await response.arrayBuffer());
      if (bytes.byteLength > maxDocumentBytes) throw new Error("The saved layout is too large to review.");
      return bytes;
    };
    const before = await readSnapshot();
    const planned = planBindingRepair(before, repair);
    details.textContent = `${planned.path} · ${repair.field === "sensor" ? "Sensor" : "Entity"}`;
    status.textContent = `${repair.entity_id} → ${repair.replacement}`;
    apply.disabled = false;
    apply.addEventListener("click", async () => {
      saving = true;
      apply.disabled = close.disabled = true;
      status.textContent = "Checking the saved layout and applying the replacement…";
      try {
        const latest = await readSnapshot();
        if (latest.length !== before.length || latest.some((byte, index) => byte !== before[index])) {
          throw new Error(changed);
        }
        const response = await fetch("/api/v1/config", {
          ...request,
          method: "PUT",
          headers: {
            ...representation,
            "Content-Type": "application/vnd.espcontrol.panel-config",
            "If-Match": etag,
          },
          body: planned.bytes.slice().buffer,
        });
        if (response.status === 409) throw new Error(changed);
        if (!response.ok) throw new Error(`The panel could not save the replacement (HTTP ${response.status}).`);
        saved = true;
        if (response.status === 202) {
          status.textContent = "Replacement saved. The panel could not update its legacy compatibility copy.";
        } else {
          reload();
        }
      } catch (error) {
        status.textContent = error instanceof Error ? error.message : "The replacement could not be saved.";
      } finally {
        saving = false;
        close.disabled = false;
      }
    }, { once: true });
  } catch (error) {
    status.textContent = error instanceof Error ? error.message : "The replacement could not be reviewed.";
  }
}
