import {
  createNativePanelConfigClient,
  updateNativePanelConfigDocument,
  NativePanelConfigCompatibilityError,
  NATIVE_BACKUP_UPDATE_REQUIRED_MESSAGE,
  nativeBackupHasInactiveRecords,
  type NativePanelConfigClient,
  type NativePanelConfigFetch,
  type NativePanelConfigSaveResult,
  type NativePanelConfigSnapshot,
} from "../features/native_panel_config";
import type { PanelConfigDocument } from "../model";
import { pageDepth, parentPageKey } from "../model/page_keys";
import { prepareTapIds, TAP_SETTING } from "../model/card_taps";
import { AI_LAYOUT_ACCESS_SETTING, aiLayoutAccessEnabled } from "../model/ai_layout_access";

export type NativePanelConfigUpdate = (document: PanelConfigDocument, etag: string) => PanelConfigDocument;
export type NativePanelConfigSaveOutcome = NativePanelConfigSaveResult | "legacy-fallback";

export interface NativePanelConfigControllerDependencies {
  readonly fetch: NativePanelConfigFetch | null;
  readonly deviceProfile: () => string;
  readonly slotCount: () => number;
  readonly entityName: (name: string) => string;
  readonly entityNameForSlot: (name: string, slot: number) => string;
  readonly normalizeHexColor: (value: string, fallback: string) => string;
  readonly showBanner: (message: string, level: "error") => void;
  readonly delay: (callback: () => void, milliseconds: number) => unknown;
  readonly saved?: (document: PanelConfigDocument) => void;
}

/** Owns native configuration discovery and serialised document writes. */
export class NativePanelConfigController {
  private client_: NativePanelConfigClient | null;
  private saveQueue_: Promise<NativePanelConfigSaveOutcome> = Promise.resolve("saved");
  private revision_ = 0;
  private saveAttemptId_ = 0;
  private legacyFallback_ = false;
  private retryDelayMs_ = 250;
  // P4 panels can still be completing their deferred native-configuration
  // setup when the web editor first loads. Allow enough time for that API to
  // become ready before deciding that the firmware only supports legacy
  // entity configuration.
  private maxDiscoveryRetries_ = 40;

  constructor(private readonly dependencies: NativePanelConfigControllerDependencies) {
    this.client_ = dependencies.fetch ? createNativePanelConfigClient(dependencies.fetch) : null;
  }

  get client(): NativePanelConfigClient | null { return this.client_; }
  set client(value: NativePanelConfigClient | null) {
    this.client_ = value;
    this.legacyFallback_ = false;
  }
  get saveQueue(): Promise<NativePanelConfigSaveOutcome> { return this.saveQueue_; }
  set saveQueue(value: Promise<NativePanelConfigSaveOutcome>) { ++this.saveAttemptId_; this.saveQueue_ = value; }
  // Snapshot/backup reads wrap the queue without creating a new write attempt.
  get saveAttemptId(): number { return this.saveAttemptId_; }
  get legacyFallback(): boolean { return this.legacyFallback_; }
  set legacyFallback(value: boolean) { this.legacyFallback_ = value; }
  get retryDelayMs(): number { return this.retryDelayMs_; }
  set retryDelayMs(value: number) { this.retryDelayMs_ = value; }
  get maxDiscoveryRetries(): number { return this.maxDiscoveryRetries_; }
  set maxDiscoveryRetries(value: number) { this.maxDiscoveryRetries_ = value; }

  begin(): Promise<boolean> {
    return this.client_ ? this.client_.discover() : Promise.resolve(false);
  }

  maxConfigValueBytes(): number | null {
    return this.client_?.maxConfigValueBytes() ?? null;
  }

  customIcons(): readonly string[] {
    return this.client_?.customIcons() ?? [];
  }

  supportsSensorColorRules(): boolean {
    return this.client_?.supportsSensorColorRules() ?? false;
  }

  supportsActionColorRules(): boolean {
    return this.client_?.supportsActionColorRules() ?? false;
  }

  supportsExtendedSensorColorRules(): boolean {
    return this.client_?.supportsExtendedSensorColorRules() ?? false;
  }

  supported(): boolean {
    return this.client_?.supported() ?? false;
  }

  markLocalEdit(): void { ++this.revision_; }
  changeRevision(): number { return this.revision_; }
  readNavigationDepth(): number { return this.client_?.readNavigationDepth() ?? 1; }
  writableNavigationDepth(): number { return this.client_?.writableNavigationDepth() ?? 1; }

  async readInitialDocument(): Promise<PanelConfigDocument | "unavailable" | "legacy"> {
    for (;;) {
      const revision = this.revision_;
      const client = this.client_;
      if (!client) return "legacy";
      await this.saveQueue_;
      const document = await client.readDocument();
      // A slow startup read can finish after an edit has already saved.
      if (revision === this.revision_ && client === this.client_) return document;
    }
  }

  readSnapshot(signal?: AbortSignal): Promise<NativePanelConfigSnapshot | null> {
    const precedingSave = this.saveQueue_, client = this.client_;
    const read = precedingSave.then(() => client?.readSnapshot(this.dependencies.deviceProfile(), signal) ?? null);
    // A refresh may recover visible state after a failed save, but cannot erase
    // that failure from the queue or race with the next edit.
    this.saveQueue_ = read.then(() => precedingSave, () => precedingSave);
    return read;
  }

  private report(result: NativePanelConfigSaveOutcome): NativePanelConfigSaveOutcome {
    if (result === "conflict") {
      this.dependencies.showBanner("Configuration changed in another browser. Reload before saving again.", "error");
    } else if (result === "mirror-failed") {
      this.dependencies.showBanner("The configuration saved, but its older-firmware copy did not. Do not downgrade this panel yet.", "error");
    } else if (result === "authentication-required") {
      this.dependencies.showBanner("This firmware requires web authentication for Wifi Sharing passwords. Sign in, enable web_server_auth, or update the panel firmware.", "error");
    } else if (result === "too-large") {
      this.dependencies.showBanner("Configuration exceeds this panel's storage capacity. Remove unused cards or subpages, or shorten labels.", "error");
    } else if (result === "nested-pages-unavailable") {
      this.dependencies.showBanner("Nested pages cannot be saved on this firmware. No settings were changed.", "error");
    } else if (result === "firmware-update-required") {
      this.dependencies.showBanner(NATIVE_BACKUP_UPDATE_REQUIRED_MESSAGE, "error");
    } else if (result === "failed") {
      this.dependencies.showBanner("Could not save the configuration. Check the connection and try again.", "error");
    }
    return result;
  }

  async waitForDiscovery(attempts = 0): Promise<boolean | "legacy-fallback" | "failed"> {
    if (this.legacyFallback_) return "legacy-fallback";
    if (this.client_?.confirmedUnsupported()) {
      this.legacyFallback_ = true;
      return "legacy-fallback";
    }
    const supported = await this.begin();
    if (supported) {
      this.legacyFallback_ = false;
      return true;
    }
    if (this.client_?.confirmedUnsupported()) {
      // Discovery has completed and confirmed that the native contract is not
      // available. Callers can now safely use the legacy entity path.
      this.legacyFallback_ = true;
      return "legacy-fallback";
    }
    if (!this.client_?.retryable()) return "failed";
    if (attempts >= this.maxDiscoveryRetries_) {
      // Only a never-native, missing endpoint can identify older firmware.
      // Busy startup/resource responses and a known-native panel restarting
      // must not route edits into its compatibility mirror.
      if (!this.client_?.canUseLegacyFallback()) return "failed";
      this.legacyFallback_ = true;
      return "legacy-fallback";
    }
    await new Promise<void>((resolve) => { this.dependencies.delay(resolve, this.retryDelayMs_); });
    return this.waitForDiscovery(attempts + 1);
  }

  schedule(update: NativePanelConfigUpdate, options?: { retryConflicts?: boolean }): Promise<NativePanelConfigSaveOutcome> | null {
    const client = this.client_;
    if (!client) return null;
    ++this.revision_;
    ++this.saveAttemptId_;
    const prepare: NativePanelConfigUpdate = (doc, etag) => prepareTapIds(update(doc, etag));
    const save = this.saveQueue_
      .then(async () => this.supported() || await this.waitForDiscovery())
      .then(async (supported) => supported === "legacy-fallback" || supported === "failed"
        ? supported
        : supported ? client.save(prepare, options) : "unsupported" as const)
      .then(async (result) => {
        if (result !== "unsupported" || !client.retryable()) return result;
        const supported = await this.waitForDiscovery();
        if (supported === "legacy-fallback" || supported === "failed") return supported;
        return supported ? client.save(prepare, options) : result;
      })
      .then((result) => {
        const document = client.lastDocument();
        if ((result === "saved" || result === "mirror-failed") && document) this.dependencies.saved?.(document);
        return this.report(result === "unsupported" ? "failed" : result);
      }, () => this.report("failed"));
    this.saveQueue_ = save;
    return save;
  }

  readForBackup(): Promise<Uint8Array | null> {
    const client = this.client_;
    const precedingSave = this.saveQueue_;
    const read = precedingSave.then(async (outcome) => {
      if (outcome !== "saved" && outcome !== "mirror-failed" && outcome !== "legacy-fallback") {
        throw new Error("The previous configuration change did not save.");
      }
      if (!client) return null;
      const available = this.supported() || await this.waitForDiscovery();
      if (available === "legacy-fallback") return null;
      if (available !== true) throw new Error("Configuration discovery is unavailable.");
      return client.readForBackup(this.dependencies.deviceProfile());
    });
    // Later edits wait for this snapshot too. A failed read must neither
    // poison the save queue nor erase a preceding failed save outcome.
    this.saveQueue_ = read.then(() => precedingSave, () => precedingSave);
    return read;
  }

  writeText(name: string, value: string): Promise<NativePanelConfigSaveOutcome> | null | false {
    if (name === this.dependencies.entityName("button_order")) {
      return this.schedule((current) => updateNativePanelConfigDocument(
        current, this.dependencies.deviceProfile(), "settings", "button_order", value,
      ));
    }
    if (name === this.dependencies.entityName("button_on_color")) {
      const color = this.dependencies.normalizeHexColor(value, "");
      if (!color) return false;
      return this.schedule((current) => updateNativePanelConfigDocument(
        current, this.dependencies.deviceProfile(), "settings", "button_on_color", color,
      ));
    }
    for (let slot = 1; slot <= this.dependencies.slotCount(); slot += 1) {
      if (name === this.dependencies.entityNameForSlot("button_config", slot)) {
        return this.schedule((current) => updateNativePanelConfigDocument(
          current, this.dependencies.deviceProfile(), "buttons", slot, value,
        ));
      }
    }
    return false;
  }

  writeButtonAndOrder(slot: number, value: string, order: string): Promise<NativePanelConfigSaveOutcome> | null | false {
    if (!Number.isInteger(slot) || slot < 1 || slot > this.dependencies.slotCount()) return false;
    return this.schedule((current) => {
      const withButton = updateNativePanelConfigDocument(
        current, this.dependencies.deviceProfile(), "buttons", slot, value,
      );
      return updateNativePanelConfigDocument(
        withButton, this.dependencies.deviceProfile(), "settings", "button_order", order,
      );
    });
  }

  writeCardTapEvents(enabled: boolean): Promise<NativePanelConfigSaveOutcome> | null {
    return this.schedule(current => updateNativePanelConfigDocument(
      current, this.dependencies.deviceProfile(), "settings", TAP_SETTING, enabled ? "1" : "",
    ));
  }

  writeAiLayoutAccess(enabled: boolean): Promise<NativePanelConfigSaveOutcome> | null {
    return this.schedule(current => updateNativePanelConfigDocument(
      current, this.dependencies.deviceProfile(), "settings", AI_LAYOUT_ACCESS_SETTING, enabled ? "1" : "",
    ));
  }

  writeDocument(document: PanelConfigDocument): Promise<NativePanelConfigSaveOutcome> | null {
    if (!this.client_) return null;
    return this.schedule((current) => {
      if (current.deviceProfile !== document.deviceProfile) {
        throw new Error("The backup targets a different device profile.");
      }
      if (!this.client_?.preservesInactiveRecords() &&
          nativeBackupHasInactiveRecords(document, this.dependencies.slotCount())) {
        throw new NativePanelConfigCompatibilityError(NATIVE_BACKUP_UPDATE_REQUIRED_MESSAGE);
      }
      // A layout backup cannot grant or revoke access to a different panel.
      return updateNativePanelConfigDocument(
        document, current.deviceProfile, "settings", AI_LAYOUT_ACCESS_SETTING, aiLayoutAccessEnabled(current) ? "1" : "",
      );
    });
  }

  writeSubpage(slot: number, value: string): Promise<NativePanelConfigSaveOutcome> | false | null {
    try {
      const depth = pageDepth(slot);
      if (!depth || (depth === 1 ? slot : parentPageKey(slot)) > this.dependencies.slotCount()) return false;
    } catch { return false; }
    return this.schedule((current) => updateNativePanelConfigDocument(
      current, this.dependencies.deviceProfile(), "subpages", slot, value,
    ));
  }
}
