export function buildWifiSettingsCard(
  request: typeof fetch,
  makeCard: (title: string, body: HTMLElement, collapsed: boolean) => HTMLElement,
  restart: () => Promise<void>,
  beforeSave: () => Promise<void>,
  infoPanel: (id: string, message: string) => HTMLElement,
): HTMLElement {
  const form = document.createElement("form");
  const card = makeCard("Wi-Fi", form, true);
  card.hidden = true;
  form.className = "sp-wifi-form";
  form.append(infoPanel("sp-wifi-notice", "The display restarts after saving. If it can’t connect, join the setup hotspot shown on its screen to correct the Wi-Fi settings."));
  const scan = document.createElement("button");
  scan.type = "button";
  scan.className = "sp-action-btn sp-cancel-btn";
  scan.textContent = "Scan networks";
  scan.hidden = true;
  function field(label: string, control: HTMLInputElement | HTMLSelectElement) {
    const wrapper = document.createElement("label");
    const caption = document.createElement("span");
    caption.className = "sp-field-label";
    caption.textContent = label;
    wrapper.append(caption, control);
    form.append(wrapper);
    return wrapper;
  }

  const networks = document.createElement("select");
  networks.className = "sp-select";
  field("Wi-Fi network", networks);
  const ssid = document.createElement("input");
  ssid.className = "sp-input";
  ssid.maxLength = 32;
  ssid.spellcheck = false;
  ssid.setAttribute("autocapitalize", "none");
  const manualField = field("Network name (SSID)", ssid);
  const password = document.createElement("input");
  password.className = "sp-input";
  password.type = "password";
  password.autocomplete = "new-password";
  const passwordField = field("Password", password);
  const hint = document.createElement("small");
  hint.id = "sp-wifi-password-hint";
  hint.textContent = "Type a new password to replace the saved one.";
  password.setAttribute("aria-describedby", hint.id);
  passwordField.after(hint);
  const save = document.createElement("button");
  save.type = "submit";
  save.className = "sp-action-btn sp-save-btn";
  save.textContent = "Save network";
  const status = document.createElement("p");
  status.setAttribute("role", "status");
  const actions = document.createElement("div");
  actions.className = "sp-wifi-actions";
  actions.append(status, scan, save);
  form.append(actions);

  let savedSsid = "";
  let hasPassword = false;
  let keepPassword = false;
  const placeholder = new Option("Choose a network", "");
  placeholder.disabled = true;
  const manual = new Option("Enter a network name…", "");
  const selectedName = () => manual.selected ? ssid.value : networks.value;
  function resetPassword() {
    keepPassword = hasPassword && selectedName() === savedSsid;
    password.value = keepPassword ? "••••••••" : "";
    password.placeholder = "Leave blank for an open network";
    hint.hidden = !keepPassword;
  }
  password.addEventListener("focus", () => { if (keepPassword) password.select(); });
  password.addEventListener("beforeinput", () => { if (keepPassword) password.select(); });
  password.addEventListener("input", () => { keepPassword = false; hint.hidden = true; });
  networks.addEventListener("change", () => {
    manualField.hidden = !manual.selected;
    ssid.required = manual.selected;
    if (manual.selected) ssid.focus();
    resetPassword();
  });
  ssid.addEventListener("input", () => { if (keepPassword && ssid.value !== savedSsid) resetPassword(); });
  function showNetworks(results: string[]) {
    const selected = networks.value || savedSsid;
    const wasManual = manual.selected && manual.parentNode === networks;
    const names = new Set([savedSsid, ...results, selected].filter(Boolean));
    networks.replaceChildren(placeholder);
    for (const name of names) networks.add(new Option(name, name));
    networks.add(manual);
    if (wasManual) manual.selected = true;
    else if (selected) networks.value = selected;
    else placeholder.selected = true;
    manualField.hidden = !manual.selected;
    ssid.required = manual.selected;
  }
  scan.addEventListener("click", async () => {
    scan.disabled = true;
    save.disabled = true;
    status.textContent = "Scanning for Wi-Fi networks…";
    try {
      // A connected panel can briefly return no SSIDs. Retry once before
      // reporting an empty scan, keeping the last useful choices intact.
      for (let attempt = 0; attempt < 2; attempt++) {
        const response = await request("/api/v1/wifi", {
          method: "POST", headers: { "X-EspControl-Request": "wifi" },
          body: new URLSearchParams({ action: "scan" }),
        });
        if (!response.ok) throw new Error();
        const result = await response.json();
        if (!Array.isArray(result.networks)) throw new Error();
        const found = new Set<string>(result.networks.filter((name: unknown) => typeof name === "string" && name.length > 0));
        if (found.size) {
          showNetworks([...found]);
          status.textContent = found.size === 1
            ? "1 network found. Open Wi-Fi network to select it."
            : `${found.size} networks found. Open Wi-Fi network to choose one.`;
          networks.focus();
          return;
        }
        if (attempt === 0) status.textContent = "No networks detected yet. Scanning again…";
      }
      status.textContent = "No networks found on this scan. Try again or enter a network name.";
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
    savedSsid = info.ssid;
    hasPassword = info.password_saved;
    scan.hidden = info.can_scan !== true;
    showNetworks(info.networks.filter((name: unknown) => typeof name === "string"));
    resetPassword();
    card.hidden = false;
  }).catch(() => {});
  form.addEventListener("submit", async event => {
    event.preventDefault();
    if (save.disabled) return;
    const name = selectedName();
    if (!name) {
      status.textContent = "Choose a Wi-Fi network or enter its name.";
      networks.focus();
      return;
    }
    const body = new URLSearchParams({ ssid: name });
    if (keepPassword && name === savedSsid) body.set("keep_password", "1");
    else body.set("password", password.value);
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
      resetPassword();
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
