export function buildWifiSettingsCard(
  request: typeof fetch,
  makeCard: (title: string, body: HTMLElement, collapsed: boolean) => HTMLElement,
  restart: () => Promise<void>,
  beforeSave: () => Promise<void>,
): HTMLElement {
  const form = document.createElement("form");
  const card = makeCard("Wi-Fi", form, true);
  card.hidden = true;
  const scan = document.createElement("button");
  scan.type = "button";
  scan.className = "sp-action-btn sp-cancel-btn";
  scan.textContent = "Scan for networks";
  scan.hidden = true;
  const picker = document.createElement("label");
  picker.textContent = "Available networks";
  picker.className = "sp-field-label";
  const networks = document.createElement("select");
  networks.className = "sp-select";
  picker.append(networks);
  picker.hidden = true;
  form.append(scan, picker);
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
  networks.addEventListener("change", () => {
    if (networks.value) { ssid.value = networks.value; sync(); }
  });
  const password = field("Password", "password");
  password.autocomplete = "new-password";
  const openLabel = document.createElement("label");
  openLabel.className = "sp-wifi-open";
  const open = document.createElement("input");
  open.type = "checkbox";
  openLabel.append(open, "Open network (no password)");
  form.append(openLabel);
  const save = document.createElement("button");
  save.type = "submit";
  save.className = "sp-action-btn sp-save-btn";
  save.textContent = "Save and restart";
  const status = document.createElement("p");
  status.setAttribute("role", "status");
  form.append(status, save);

  let savedSsid = "";
  let hasPassword = false;
  const canKeepPassword = () => hasPassword && ssid.value === savedSsid;
  function sync() {
    password.disabled = open.checked;
    password.required = !open.checked && !canKeepPassword();
    password.placeholder = canKeepPassword() && !open.checked ? "Keep saved password" : "";
  }
  ssid.addEventListener("input", () => { networks.value = ssid.value; sync(); });
  open.addEventListener("change", sync);
  function showNetworks(results: unknown[]) {
    networks.replaceChildren(new Option("Choose a network", ""));
    const names = new Set(results.filter((name): name is string => typeof name === "string" && !!name));
    for (const name of names) networks.add(new Option(name, name));
    if (names.has(ssid.value)) networks.value = ssid.value;
    picker.hidden = names.size === 0;
    return names.size;
  }
  scan.addEventListener("click", async () => {
    scan.disabled = true;
    save.disabled = true;
    status.textContent = "Scanning for Wi-Fi networks…";
    try {
      const response = await request("/api/v1/wifi", {
        method: "POST", headers: { "X-EspControl-Request": "wifi" },
        body: new URLSearchParams({ action: "scan" }),
      });
      if (!response.ok) throw new Error();
      const result = await response.json();
      if (!Array.isArray(result.networks)) throw new Error();
      status.textContent = showNetworks(result.networks)
        ? "Select a network or enter its name below."
        : "No networks found. Try again or enter a network name.";
    } catch {
      status.textContent = "Scan failed. Try again or enter a network name.";
    } finally {
      scan.disabled = false;
      save.disabled = false;
    }
  });
  // A hosted editor may be running on older or Ethernet-only firmware.
  void request("/api/v1/wifi", { cache: "no-store" }).then(async response => {
    if (!response.ok) return;
    const info = await response.json();
    if (typeof info.ssid !== "string" || typeof info.password_saved !== "boolean" || !Array.isArray(info.networks)) return;
    savedSsid = ssid.value = info.ssid;
    hasPassword = info.password_saved;
    open.checked = !!savedSsid && !hasPassword;
    scan.hidden = info.can_scan !== true;
    showNetworks(info.networks);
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
    scan.disabled = true;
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
      scan.disabled = false;
      status.textContent = error instanceof Error ? error.message : "Could not change Wi-Fi.";
      save.disabled = false;
    }
  });
  return card;
}
