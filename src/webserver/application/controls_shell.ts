import type { AppState } from "../state/types";
import type { UiRuntimeState } from "./state";
import { DIAGNOSTICS_CARD_ID, DIAGNOSTICS_HASH } from "./settings_diagnostics";

export function renderPanelBrand(brand: Element, document: Document, name?: string): void {
    brand.textContent = "";
    const title = document.createElement("span");
    title.className = "sp-brand-title";
    title.textContent = "EspControl";
    brand.appendChild(title);
    if (name) {
        const label = document.createElement("span");
        label.className = "sp-brand-name";
        label.textContent = " " + name;
        brand.appendChild(label);
    }
}

export interface ControlsShellDependencies {
    readonly document: Document;
    readonly panelName?: () => string | undefined;
    readonly state: AppState;
    readonly schedule: typeof setTimeout;
    readonly cancelSchedule: (handle: any) => void;
    readonly settingsShown?: () => void;
    readonly buildSettingsPage: (parent: HTMLElement) => void;
    readonly closeSettings: () => void;
    readonly postButtonPress: (name: string) => Promise<Response>;
    readonly waitForReboot: () => void;
    readonly hideContextMenu: () => void;
    readonly hideSettingsOverlay: () => void;
    readonly clearPlaceholder: () => void;
    readonly updatePreviewHint: () => void;
    readonly renderPreview: () => void;
}

export interface ControlsShellFeature {
    readonly createMdiIcon: (name?: any, className?: any) => HTMLElement;
    readonly createActionButton: (className?: any, label?: any, iconName?: any, ariaLabel?: any) => HTMLButtonElement;
    readonly createDisclosureChevron: (className?: any) => HTMLElement;
    readonly showBanner: (msg?: any, type?: any) => void;
    readonly buildUI: () => void;
    readonly buildHeader: (parent?: any) => void;
    readonly buildScreenPage: (parent?: any) => void;
    readonly buildApplyBar: () => HTMLElement;
    readonly switchTab: (tab?: any) => void;
    readonly syncTabChrome: () => void;
    readonly isConfigLocked: () => boolean;
    readonly syncConfigLockUi: () => void;
    readonly setConfigLocked: (locked?: any, reason?: any) => void;
}

export function createControlsShellFeature(
    runtime: UiRuntimeState,
    dependencies: ControlsShellDependencies,
): ControlsShellFeature {
    const els = runtime.els;
    const document = dependencies.document;
    const state = dependencies.state;
    // ── Build UI ───────────────────────────────────────────────────────────
    function createMdiIcon(this: any, name?: any, className?: any) {
        var icon: any = document.createElement("span");
        icon.className = (className || "mdi") + " mdi-" + name;
        icon.setAttribute("aria-hidden", "true");
        return icon;
    }
    function createActionButton(this: any, className?: any, label?: any, iconName?: any, ariaLabel?: any) {
        var btn: any = document.createElement("button");
        btn.type = "button";
        btn.className = className;
        if (ariaLabel)
            btn.setAttribute("aria-label", ariaLabel);
        if (iconName)
            btn.appendChild(createMdiIcon(iconName));
        if (label)
            btn.appendChild(document.createTextNode(label));
        return btn;
    }
    function createDisclosureChevron(this: any, className?: any) {
        var wrap: any = document.createElement("span");
        wrap.className = className;
        var svg: any = document.createElementNS("http://www.w3.org/2000/svg", "svg");
        svg.setAttribute("viewBox", "0 0 24 24");
        svg.setAttribute("fill", "none");
        svg.setAttribute("stroke", "currentColor");
        svg.setAttribute("stroke-width", "2.5");
        svg.setAttribute("stroke-linecap", "round");
        svg.setAttribute("stroke-linejoin", "round");
        var path: any = document.createElementNS("http://www.w3.org/2000/svg", "path");
        path.setAttribute("d", "M6 9l6 6 6-6");
        svg.appendChild(path);
        wrap.appendChild(svg);
        return wrap;
    }
    function showBanner(this: any, msg?: any, type?: any) {
        if (!els.banner)
            return;
        els.banner.textContent = msg;
        els.banner.className = "sp-banner sp-" + type;
        if (type === "error" || type === "success" || type === "warning") {
            dependencies.cancelSchedule(els._bannerTimer);
            els._bannerTimer = dependencies.schedule(function (this: any) {
                els.banner.className = "sp-banner";
            }, 10000);
        }
    }
    function buildUI(this: any) {
        var root: any = document.createElement("div");
        root.id = "sp-app";
        var banner: any = document.createElement("div");
        banner.className = "sp-banner";
        root.appendChild(banner);
        els.banner = banner;
        buildHeader(root);
        buildScreenPage(root);
        dependencies.buildSettingsPage(root);
        var app: any = document.querySelector("esp-app");
        if (app) {
            app.parentNode.insertBefore(root, app);
        }
        else {
            document.body.insertBefore(root, document.body.firstChild);
        }
        els.root = root;
        for (const page of [els.screenPage, els.settingsPage, els.devicePage]) {
            page.setAttribute("role", "tabpanel");
            page.setAttribute("aria-labelledby", page.id.replace("sp-", "sp-tab-"));
        }
        const openDiagnostics = document.defaultView?.location.hash === DIAGNOSTICS_HASH;
        switchTab(openDiagnostics ? "device" : "screen");
        if (openDiagnostics)
            root.querySelector(`#${DIAGNOSTICS_CARD_ID} .card-header`)?.click();
    }
    function buildHeader(this: any, parent?: any) {
        var header: any = document.createElement("div");
        header.className = "sp-header";
        var brand: any = document.createElement("div");
        brand.className = "sp-brand";
        renderPanelBrand(brand, document, dependencies.panelName?.());
        header.appendChild(brand);
        var nav: any = document.createElement("nav");
        nav.className = "sp-nav";
        nav.setAttribute("aria-label", "Primary");
        const tabList = document.createElement("div");
        tabList.setAttribute("role", "tablist");
        tabList.setAttribute("aria-label", "Configuration");
        nav.appendChild(tabList);
        const tabs = [
            { id: "screen", label: "Layout" },
            { id: "settings", label: "Screen" },
            { id: "device", label: "System" },
        ];
        tabs.forEach((t, index) => {
            const tab = document.createElement("button");
            tab.type = "button";
            tab.id = "sp-tab-" + t.id;
            tab.setAttribute("aria-controls", "sp-" + t.id);
            tab.className = "sp-tab";
            tab.setAttribute("role", "tab");
            tab.setAttribute("aria-selected", "false");
            tab.textContent = t.label;
            tab.addEventListener("click", function (this: any) { switchTab(t.id); });
            tab.addEventListener("keydown", event => {
                const next = event.key === "ArrowRight" ? index + 1 :
                    event.key === "ArrowLeft" ? index - 1 :
                    event.key === "Home" ? 0 : event.key === "End" ? tabs.length - 1 : null;
                if (next === null) return;
                event.preventDefault();
                const target = tabs[(next + tabs.length) % tabs.length]!;
                switchTab(target.id);
                els["tab_" + target.id].focus();
            });
            tabList.appendChild(tab);
            els["tab_" + t.id] = tab;
        });
        var docsLink: any = document.createElement("a");
        docsLink.className = "sp-tab sp-tab-docs";
        docsLink.href = "https://jtenniswood.github.io/espcontrol/";
        docsLink.target = "_blank";
        docsLink.rel = "noopener";
        docsLink.appendChild(document.createTextNode("Docs "));
        docsLink.appendChild(createMdiIcon("arrow-top-right"));
        nav.appendChild(docsLink);
        header.appendChild(nav);
        parent.appendChild(header);
    }
    function buildScreenPage(this: any, parent?: any) {
        var page: any = document.createElement("div");
        page.id = "sp-screen";
        page.className = "sp-page";
        var selectionBar: any = document.createElement("div");
        selectionBar.className = "sp-selection-bar";
        els.selectionBar = selectionBar;
        page.appendChild(selectionBar);
        var wrap: any = document.createElement("div");
        wrap.className = "sp-wrap";
        wrap.innerHTML =
            '<div class="sp-screen">' +
                '<div class="sp-topbar">' +
                '<div class="sp-clockbar-section sp-clockbar-left" data-clockbar-section="left"></div>' +
                '<div class="sp-clockbar-section sp-clockbar-middle" data-clockbar-section="middle"></div>' +
                '<div class="sp-clockbar-section sp-clockbar-right" data-clockbar-section="right"></div>' +
                "</div>" +
                '<div class="sp-main"></div>' +
                "</div>";
        page.appendChild(wrap);
        els.previewWrap = wrap;
        els.previewScreen = wrap.querySelector(".sp-screen");
        els.topbar = wrap.querySelector(".sp-topbar");
        els.clockBarSections = {
            left: wrap.querySelector('[data-clockbar-section="left"]'),
            middle: wrap.querySelector('[data-clockbar-section="middle"]'),
            right: wrap.querySelector('[data-clockbar-section="right"]'),
        };
        els.clockBarItems = {};
        els.previewMain = wrap.querySelector(".sp-main");
        els.previewMain.setAttribute("role", "grid");
        els.previewMain.setAttribute("aria-label", "Button grid");
        var hint: any = document.createElement("div");
        hint.className = "sp-hint";
        hint.textContent = "tap to select \u2022 shift/ctrl+tap to multi-select \u2022 right click to manage";
        els.previewHint = hint;
        page.appendChild(hint);
        var overlay: any = document.createElement("div");
        overlay.className = "sp-settings-overlay";
        var modal: any = document.createElement("div");
        modal.className = "sp-settings-modal";
        var closeBtn: any = document.createElement("button");
        closeBtn.className = "sp-settings-close";
        closeBtn.innerHTML = '<svg class="sp-settings-close-icon" viewBox="0 0 24 24" aria-hidden="true" focusable="false">' +
            '<path d="M19 6.41 17.59 5 12 10.59 6.41 5 5 6.41 10.59 12 5 17.59 6.41 19 12 13.41 17.59 19 19 17.59 13.41 12z"></path>' +
            '</svg>';
        closeBtn.setAttribute("aria-label", "Close settings");
        closeBtn.addEventListener("click", dependencies.closeSettings);
        modal.appendChild(closeBtn);
        var config: any = document.createElement("div");
        config.className = "sp-config";
        els.buttonSettings = config;
        modal.appendChild(config);
        overlay.appendChild(modal);
        page.appendChild(overlay);
        els.settingsOverlay = overlay;
        page.appendChild(buildApplyBar());
        parent.appendChild(page);
        els.screenPage = page;
    }
    // ── Shell controls ───────────────────────────────────────────────────
    function buildApplyBar(this: any) {
        var bar: any = document.createElement("div");
        bar.className = "sp-apply-bar";
        var btn: any = document.createElement("button");
        btn.className = "sp-apply-btn";
        btn.textContent = "Apply Configuration";
        btn.addEventListener("click", function (this: any) {
            if (isConfigLocked())
                return;
            if (document.activeElement && "blur" in document.activeElement) {
                (document.activeElement as HTMLElement).blur();
            }
            setConfigLocked(true, "Restarting device\u2026");
            dependencies.schedule(function (this: any) {
                dependencies.postButtonPress("Apply Configuration").then(function (this: any, response?: any) {
                    if (response && response.ok) {
                        dependencies.waitForReboot();
                    }
                    else if (response) {
                        setConfigLocked(false);
                    }
                });
            }, 600);
        });
        bar.appendChild(btn);
        var note: any = document.createElement("div");
        note.className = "sp-apply-note";
        note.textContent = "Restarts the device to apply changes";
        bar.appendChild(note);
        return bar;
    }
    function switchTab(this: any, tab?: any) {
        const returningToSettings = tab === "settings" && state.activeTab !== "settings";
        const returningToScreen = tab === "screen" && state.activeTab !== "screen";
        state.activeTab = tab;
        if (els.root)
            els.root.setAttribute("data-active-tab", tab);
        ["screen", "settings", "device"].forEach(function (this: any, t?: any) {
            els["tab_" + t].tabIndex = tab === t ? 0 : -1;
            els["tab_" + t].className = "sp-tab" + (tab === t ? " active" : "");
            els["tab_" + t].setAttribute("aria-selected", tab === t ? "true" : "false");
        });
        els.screenPage.className = "sp-page" + (tab === "screen" ? " active" : "");
        els.settingsPage.className = "sp-page" + (tab === "settings" ? " active" : "");
        els.devicePage.className = "sp-page" + (tab === "device" ? " active" : "");
        syncTabChrome();
        if (returningToScreen) dependencies.renderPreview();
        if (returningToSettings) dependencies.settingsShown?.();
    }
    function syncTabChrome(this: any) {
        var support: any = document.querySelector(".sp-support-btn");
        if (support)
            support.classList.remove("sp-support-hidden");
    }
    function isConfigLocked(this: any) {
        return !!state.configLocked || !!state.nativeConfigReadOnly || !!state.nativeConfigLoading || !!state.nativeTransferActive;
    }
    function syncConfigLockUi(this: any) {
        const previewLocked = !!state.configLocked || !!state.nativeConfigLoading || !!state.nativeTransferActive ||
            (!!state.nativeConfigReadOnly && !state.nativePanelDocument);
        if (els.root) {
            els.root.classList.toggle("sp-config-locked", previewLocked);
        }
        if (els.previewMain) {
            els.previewMain.setAttribute("aria-disabled", previewLocked ? "true" : "false");
        }
        if (els.root) {
            var text: any = state.nativeConfigReadOnly ? "Read-only configuration" : state.nativeTransferActive ? "Updating cards\u2026" : state.nativeConfigLoading ? "Loading pages\u2026" : "Waiting for device\u2026";
            if ((state.configLockReason || "").indexOf("Restarting") !== -1)
                text = "Restarting\u2026";
            els.root.querySelectorAll(".sp-apply-btn").forEach(function (this: any, btn?: any) {
                btn.disabled = isConfigLocked();
                btn.textContent = isConfigLocked() ? text : "Apply Configuration";
            });
        }
        dependencies.updatePreviewHint();
    }
    function setConfigLocked(this: any, locked?: any, reason?: any) {
        var nextLocked: any = !!locked;
        state.configLocked = nextLocked;
        state.configLockReason = nextLocked ? (reason || "Reconnecting to device\u2026") : "";
        if (nextLocked) {
            dependencies.hideContextMenu();
            dependencies.hideSettingsOverlay();
            state.settingsDraft = null;
            state.selectedSlots = [];
            state.lastClickedSlot = -1;
            state.subpageSelectedSlots = [];
            state.subpageLastClicked = -1;
            if (runtime.dragSrcEl) {
                runtime.dragSrcEl.classList.remove("sp-dragging");
                runtime.dragSrcEl = null;
            }
            runtime.dragSrcPos = -1;
            runtime.previewDropIdx = -1;
            dependencies.clearPlaceholder();
        }
        syncConfigLockUi();
        if (els.previewMain)
            dependencies.renderPreview();
    }
    return {
        createMdiIcon,
        createActionButton,
        createDisclosureChevron,
        showBanner,
        buildUI,
        buildHeader,
        buildScreenPage,
        buildApplyBar,
        switchTab,
        syncTabChrome,
        isConfigLocked,
        syncConfigLockUi,
        setConfigLocked,
    };
}
