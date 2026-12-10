export function buildWifiSettingsCard(
  request: typeof fetch,
  makeCard: (title: string, body: HTMLElement, collapsed: boolean) => HTMLElement,
  restart: () => Promise<void>,
  beforeSave: () => Promise<void>,
): HTMLElement {
  const form = document.createElement("form");
  const card = makeCard("Wi-Fi", form, true);
  card.hidden = true;
  const networks = document.createElement("datalist");
  networks.id = "sp-wifi-networks";
  function field(label: string, type: string) {
    const wrapper = document.createElement("label");
    wrapper.className = "sp-field";
    const caption = document.createElement("span");
    caption.className = "sp-field-label";
    caption.textContent = label;
    const input = document.createElement("input");
    input.className = "sp-input";
    input.type = type;
    wrapper.append(caption, input);
    form.append(wrapper);
    return input;
  }
  const ssid = field("Network name (SSID)", "text");
  ssid.required = true;
  ssid.maxLength = 32;
  ssid.spellcheck = false;
  ssid.setAttribute("autocapitalize", "none");
  ssid.setAttribute("list", networks.id);
  const password = field("Password", "password");
  password.autocomplete = "new-password";
  const open = field("Open network (no password)", "checkbox");
  open.className = "";
  const save = document.createElement("button");
  save.type = "submit";
  save.className = "sp-action-btn sp-save-btn";
  save.textContent = "Save and restart";
  const status = document.createElement("p");
  status.setAttribute("role", "status");
  form.append(networks, status, save);

  let savedSsid = "";
  let hasPassword = false;
  const canKeepPassword = () => hasPassword && ssid.value === savedSsid;
  function sync() {
    password.disabled = open.checked;
    password.required = !open.checked && !canKeepPassword();
    password.placeholder = canKeepPassword() && !open.checked ? "Keep saved password" : "";
  }
  ssid.addEventListener("input", sync);
  open.addEventListener("change", sync);
  // A hosted editor may be running on older or Ethernet-only firmware.
  void request("/api/v1/wifi", { cache: "no-store" }).then(async response => {
    if (!response.ok) return;
    const info = await response.json();
    if (typeof info.ssid !== "string" || typeof info.password_saved !== "boolean" || !Array.isArray(info.networks)) return;
    savedSsid = ssid.value = info.ssid;
    hasPassword = info.password_saved;
    open.checked = !!savedSsid && !hasPassword;
    for (const name of info.networks) {
      if (typeof name !== "string" || !name) continue;
      const option = document.createElement("option");
      option.value = name;
      networks.append(option);
    }
    sync();
    card.hidden = false;
  }).catch(() => {});
  form.addEventListener("submit", async event => {
    event.preventDefault();
    if (save.disabled) return;
    const body = new URLSearchParams({ ssid: ssid.value });
    if (!open.checked && !password.value && canKeepPassword()) body.set("keep_password", "1");
    else body.set("password", open.checked ? "" : password.value);
    save.disabled = true;
    try {
      await beforeSave();
      const response = await request("/api/v1/wifi", {
        method: "POST", headers: { "X-EspControl-Request": "wifi" }, body,
      });
      if (!response.ok) throw new Error(response.status === 400
        ? "Use a network name of up to 32 bytes and a password of 8–63 bytes or 64 hex digits."
        : "Could not save Wi-Fi. Reload the page and try again.");
      password.value = "";
      savedSsid = body.get("ssid")!;
      hasPassword = body.has("keep_password") || !!body.get("password");
      sync();
      status.textContent = "Wi-Fi saved. After the panel restarts, reopen it on the selected network.";
      await restart();
    } catch (error) {
      status.textContent = error instanceof Error ? error.message : "Could not change Wi-Fi.";
      save.disabled = false;
    }
  });
  return card;
}
