import { createCardImageApi, type CardImageHttpRequest, type CardImageHttpResponse } from "../api/card_image_api";
export type { CardImageHttpRequest, CardImageHttpResponse } from "../api/card_image_api";
import type { CardConfig } from "../contracts/types";
import { CARD_IMAGE_STORAGE_GUIDE_URL, CARD_IMAGE_STORAGE_SETUP_MESSAGE } from "./card_image_storage";
import type {
  BackupArchiveEntries,
  BackupArchiveEntry,
  BackupAssetProvider,
} from "./backup";

export class CardImageStorageUnavailableError extends Error {
  constructor() { super(CARD_IMAGE_STORAGE_SETUP_MESSAGE + " Guide: " + CARD_IMAGE_STORAGE_GUIDE_URL); }
}

export interface CardImageItem {
  readonly id: string;
  readonly name: string;
  readonly size: number;
  readonly width?: number;
  readonly height?: number;
}

export interface CardImageLibraryInfo {
  readonly available: boolean;
  readonly requiresUsbFlash: boolean;
  readonly formatVersion: number;
  readonly referenceTransactions: boolean;
  readonly restoreTransactions: boolean;
  readonly maxActiveBackgrounds: number;
  readonly storageBytes: number;
  readonly usedBytes: number;
  readonly freeBytes: number;
  readonly maxBytes: number;
}

export interface CardImagesFeatureDependencies {
  readonly maxActiveBackgrounds: number;
  fetch(url: string, request?: CardImageHttpRequest): Promise<CardImageHttpResponse>;
  normalizeId(value: unknown): string;
  imageUrl(id: string): string;
  targetSize(): number;
  uploadMaxBytes(): number;
  minimumQuality(): number;
  optimize?(file: Blob, options: CardImageOptimizationOptions): Promise<OptimizedCardImage>;
}

export interface CardImageOptimizationOptions {
  targetSize: number;
  maxBytes: number;
  minimumQuality: number;
}

export interface OptimizedCardImage extends Blob {
  readonly optimizedWidth: number;
  readonly optimizedHeight: number;
  readonly optimizedQuality: number;
}

export interface CardImagesFeature {
  list(force?: boolean): Promise<CardImageItem[]>;
  info(): CardImageLibraryInfo;
  cachedImages(): CardImageItem[];
  replaceCachedImages(images: readonly CardImageItem[]): void;
  invalidate(): void;
  resize(file: Blob): Promise<OptimizedCardImage>;
  upload(file: Blob): Promise<CardImageItem>;
  uploadBytes(bytes: Uint8Array, failureMessage?: string, restoreSession?: string): Promise<CardImageItem>;
  rename(id: unknown, name: unknown): Promise<CardImageItem>;
  delete(id: unknown): Promise<void>;
  readBytes(id: unknown): Promise<Uint8Array>;
  beginRestore(): Promise<string | null>;
  commitRestore(session: string): Promise<void>;
  rollbackRestore(session: string): Promise<void>;
}

export interface CardImageReferencePlan {
  readonly buttons?: readonly CardConfig[];
  readonly subpages?: Readonly<Record<string, { readonly buttons?: readonly CardConfig[] } | null | undefined>>;
}

export interface CardImageBackupDependencies {
  normalizeId(value: unknown): string;
  imageId(button: CardConfig): string;
  setImageId(button: CardConfig, id: string): void;
}

export interface CardImageReferenceSnapshot {
  readonly changed: number;
  restore(): void;
  persist(): void;
}

export interface CardImageDeletionDependencies {
  waitForPendingPosts(): Promise<unknown>;
  resetPostError(): void;
  clearReferences(): CardImageReferenceSnapshot;
  postsHadError(): boolean;
  deleteImage(): Promise<void>;
  rerender(): void;
}

export interface CardImageDeviceDeletionDependencies {
  waitForPendingPosts(): Promise<unknown>;
  resetPostError(): void;
  deleteImage(): Promise<void>;
  clearLocalReferences(): void;
  rerender(): void;
}

export const CARD_IMAGE_SAVE_FAILURE_MESSAGE =
  "Card changes could not be saved, so the image was not deleted.";

export async function deleteCardImageWithDeviceTransaction(
  dependencies: CardImageDeviceDeletionDependencies,
): Promise<boolean> {
  await dependencies.waitForPendingPosts();
  dependencies.resetPostError();
  await dependencies.deleteImage();
  dependencies.clearLocalReferences();
  dependencies.rerender();
  return true;
}

export async function deleteCardImageConfigurationFirst(
  dependencies: CardImageDeletionDependencies,
): Promise<boolean> {
  await dependencies.waitForPendingPosts();
  dependencies.resetPostError();
  const snapshot = dependencies.clearReferences();
  await dependencies.waitForPendingPosts();
  if (dependencies.postsHadError()) {
    snapshot.restore();
    dependencies.resetPostError();
    snapshot.persist();
    await dependencies.waitForPendingPosts();
    dependencies.rerender();
    throw new Error(CARD_IMAGE_SAVE_FAILURE_MESSAGE);
  }
  try {
    await dependencies.deleteImage();
  } catch (error) {
    snapshot.restore();
    dependencies.resetPostError();
    snapshot.persist();
    await dependencies.waitForPendingPosts();
    const restoreFailed = dependencies.postsHadError();
    dependencies.resetPostError();
    dependencies.rerender();
    if (restoreFailed) throw new Error(CARD_IMAGE_SAVE_FAILURE_MESSAGE);
    throw error;
  }
  return true;
}

interface CardImageListPayload {
  readonly available?: unknown;
  readonly requires_usb_flash?: unknown;
  readonly format_version?: unknown;
  readonly reference_transactions?: unknown;
  readonly restore_transactions?: unknown;
  readonly max_active_backgrounds?: unknown;
  readonly storage_bytes?: unknown;
  readonly used_bytes?: unknown;
  readonly free_bytes?: unknown;
  readonly max_bytes?: unknown;
  readonly images?: unknown;
}

interface CardImageManifestItem {
  readonly id: string;
  readonly name: string;
  readonly file: string;
}

function integer(value: unknown): number {
  return parseInt(String(value), 10) || 0;
}

function imageItem(value: unknown, normalizeId: (value: unknown) => string): CardImageItem | null {
  if (!value || typeof value !== "object") return null;
  const raw = value as Record<string, unknown>;
  const id = normalizeId(raw.id);
  if (!id) return null;
  const width = integer(raw.width);
  const height = integer(raw.height);
  return {
    id,
    name: String(raw.name || id),
    size: Math.max(0, integer(raw.size)),
    ...(width > 0 ? { width } : {}),
    ...(height > 0 ? { height } : {}),
  };
}

export function createCardImagesFeature(dependencies: CardImagesFeatureDependencies): CardImagesFeature {
  const api = createCardImageApi(dependencies.fetch, dependencies.imageUrl);
  let loaded = false;
  let storageChecked = false;
  let generation = 0;
  let pendingList: Promise<CardImageItem[]> | null = null;
  let images: CardImageItem[] = [];
  let libraryInfo: CardImageLibraryInfo = {
    available: false,
    requiresUsbFlash: false,
    formatVersion: 0,
    referenceTransactions: false,
    restoreTransactions: false,
    maxActiveBackgrounds: dependencies.maxActiveBackgrounds,
    storageBytes: 0,
    usedBytes: 0,
    freeBytes: 0,
    maxBytes: 0,
  };

  const invalidateItems = (): void => {
    generation++;
    pendingList = null;
    loaded = false;
    images = [];
  };

  const invalidate = (): void => {
    invalidateItems();
    storageChecked = false;
  };

  const list = async (force = false): Promise<CardImageItem[]> => {
    if (!force && loaded) return images.slice();
    if (pendingList) return pendingList;
    const started = generation;
    const request = (async () => {
      const response = await api.list();
      if (started !== generation) return list();
      if (response.status === 404) {
        images = [];
        libraryInfo = { ...libraryInfo, available: false, requiresUsbFlash: true };
        loaded = true;
        throw new CardImageStorageUnavailableError();
      }
      if (!response.ok) throw new Error("Could not load images.");
      const payload = await response.json() as CardImageListPayload;
      if (started !== generation) return list();
      const rawImages = Array.isArray(payload?.images) ? payload.images : [];
      images = rawImages
        .map((item) => imageItem(item, dependencies.normalizeId))
        .filter((item): item is CardImageItem => item !== null);
      libraryInfo = {
        available: !!payload?.available,
        requiresUsbFlash: !!payload?.requires_usb_flash,
        formatVersion: integer(payload?.format_version),
        referenceTransactions: !!payload?.reference_transactions,
        restoreTransactions: !!payload?.restore_transactions,
        maxActiveBackgrounds: integer(payload?.max_active_backgrounds) || dependencies.maxActiveBackgrounds,
        storageBytes: integer(payload?.storage_bytes),
        usedBytes: integer(payload?.used_bytes),
        freeBytes: integer(payload?.free_bytes),
        maxBytes: integer(payload?.max_bytes),
      };
      loaded = true;
      storageChecked = true;
      return images.slice();
    })();
    pendingList = request;
    try { return await request; }
    finally { if (pendingList === request) pendingList = null; }
  };

  const decodeUploadResponse = async (response: CardImageHttpResponse, fallback: string): Promise<CardImageItem> => {
    if (!response.ok) {
      const message = await response.text();
      throw new Error(message || fallback);
    }
    const item = imageItem(await response.json(), dependencies.normalizeId);
    if (!item) throw new Error(fallback);
    // A mutation makes the list stale, but does not change storage support.
    // A restore can upload and rename many images in one transaction.
    invalidateItems();
    return item;
  };

  const uploadBytes = (
    bytes: Uint8Array,
    failureMessage = "Could not upload image.",
    restoreSession?: string,
  ): Promise<CardImageItem> => requireStorage().then(() =>
    api.upload(bytes, restoreSession).then((response) => decodeUploadResponse(response, failureMessage)));

  const requireStorage = async (): Promise<void> => {
    if (pendingList) await pendingList;
    else if (!storageChecked) await list();
    if (libraryInfo.requiresUsbFlash) throw new CardImageStorageUnavailableError();
    if (!libraryInfo.available) throw new Error("Could not access card image storage. Reload the page and try again.");
  };

  const resize = (file: Blob): Promise<OptimizedCardImage> => {
    if (!dependencies.optimize) return Promise.reject(new Error("Image optimization is unavailable."));
    return dependencies.optimize(file, { targetSize: dependencies.targetSize(),
      maxBytes: dependencies.uploadMaxBytes(), minimumQuality: dependencies.minimumQuality() });
  };

  return {
    list,
    info: () => ({ ...libraryInfo }),
    cachedImages: () => images.slice(),
    replaceCachedImages(value) {
      invalidate();
      images = value.slice();
      loaded = images.length > 0;
    },
    invalidate,
    resize,
    async upload(file) {
      await requireStorage();
      const optimized = await resize(file);
      return decodeUploadResponse(await api.upload(optimized), "Could not upload image.");
    },
    uploadBytes,
    async rename(value, name) {
      await requireStorage();
      const id = dependencies.normalizeId(value);
      if (!id) throw new Error("Could not rename image.");
      return decodeUploadResponse(await api.rename(id, String(name || "")), "Could not rename image.");
    },
    async delete(value) {
      const id = dependencies.normalizeId(value);
      if (!id) return;
      await requireStorage();
      const response = await api.delete(id);
      if (!response.ok) {
        const message = await response.text();
        throw new Error(message || "Could not delete image.");
      }
      invalidateItems();
    },
    async readBytes(value) {
      const id = dependencies.normalizeId(value);
      if (!id) throw new Error("Could not read image.");
      const response = await api.read(id);
      if (!response.ok) throw new Error(`Could not read image ${id}`);
      return new Uint8Array(await response.arrayBuffer());
    },
    async beginRestore() {
      await requireStorage();
      if (!libraryInfo.restoreTransactions) return null;
      const response = await api.beginRestore();
      if (!response.ok) throw new Error((await response.text()) || "Could not start backup restore.");
      const payload = await response.json() as { session?: unknown };
      const session = String(payload.session || "");
      if (!/^[a-f0-9]{16}$/.test(session)) throw new Error("Could not start backup restore.");
      return session;
    },
    async commitRestore(session) {
      const response = await api.commitRestore(session);
      if (!response.ok) throw new Error((await response.text()) || "Could not commit backup restore.");
      invalidate();
    },
    async rollbackRestore(session) {
      const response = await api.rollbackRestore(session);
      if (!response.ok) throw new Error((await response.text()) || "Could not roll back backup restore.");
      invalidate();
    },
  };
}

export function createCardImageBackupAssetProvider(
  cardImages: CardImagesFeature,
  dependencies: CardImageBackupDependencies,
): BackupAssetProvider<CardImageReferencePlan> {
  const createArchiveEntries = async (): Promise<BackupArchiveEntry[]> => {
    const manifest = { format: "espcontrol.card-images", version: 1, images: [] as CardImageManifestItem[] };
    const entries: BackupArchiveEntry[] = [];
    const images = await cardImages.list(true);
    if (cardImages.info().requiresUsbFlash) throw new CardImageStorageUnavailableError();
    if (!cardImages.info().available) throw new Error("Could not access card image storage.");
    for (const image of images) {
      const file = `images/${image.id}.jpg`;
      manifest.images.push({ id: image.id, name: image.name || image.id, file });
      try {
        const bytes = await cardImages.readBytes(image.id);
        // A chunked image response can end early even with HTTP 200.
        if (!bytes.length || bytes.length !== image.size) throw new Error("Incomplete image.");
        entries.push({ name: file, bytes });
      } catch {
        throw new Error(`Could not read image ${image.name || image.id}`);
      }
    }
    entries.unshift({
      name: "images.json",
      bytes: new TextEncoder().encode(JSON.stringify(manifest, null, 2)),
    });
    return entries;
  };

  const createRestore: BackupAssetProvider<CardImageReferencePlan>["createRestore"] = (entries) => {
    let activeRestoreSession: string | null = null;
    const createdIds: string[] = [];
    const pendingRenames: Array<{ id: string; name: string }> = [];
    let references: Record<string, string> = {};
    const restoreArchiveEntries = async (
      entries?: BackupArchiveEntries | null,
    ): Promise<Record<string, string>> => {
      if (!entries?.["images.json"]) return {};
      let manifest: unknown;
      try {
        manifest = JSON.parse(new TextDecoder().decode(entries["images.json"]));
      } catch {
        throw new Error("ZIP backup has an invalid image manifest.");
      }
      if (!manifest || typeof manifest !== "object") {
        throw new Error("ZIP backup has an unsupported image manifest.");
      }
      const rawManifest = manifest as Record<string, unknown>;
      if (rawManifest.format !== "espcontrol.card-images" || rawManifest.version !== 1 ||
          !Array.isArray(rawManifest.images)) {
        throw new Error("ZIP backup has an unsupported image manifest.");
      }

      const archived: Array<{ item: CardImageManifestItem; bytes: Uint8Array }> = [];
      const seen = new Set<string>();
      for (const value of rawManifest.images) {
        if (!value || typeof value !== "object") {
          throw new Error("ZIP backup has an invalid or missing archived card image.");
        }
        const raw = value as Record<string, unknown>;
        const id = dependencies.normalizeId(raw.id);
        const file = String(raw.file || "");
        const bytes = entries[file];
        if (!id || seen.has(id) || file !== `images/${id}.jpg` || !bytes) {
          throw new Error("ZIP backup has an invalid or missing archived card image.");
        }
        seen.add(id);
        archived.push({
          item: { id, name: String(raw.name || id).trim() || id, file },
          bytes,
        });
      }
      if (archived.length === 0) return {};

      const references: Record<string, string> = {};
      const existing = await cardImages.list(true);
      const info = cardImages.info();
      if (info.requiresUsbFlash) throw new CardImageStorageUnavailableError();
      if (!info.available) throw new Error("Card image storage is unavailable on this display.");
      const existingById = new Map(existing.map((image) => [image.id, image]));
      const existingIds = new Set(existingById.keys());
      const needsUpload = archived.some((image) => !existingIds.has(image.item.id));
      activeRestoreSession = needsUpload ? await cardImages.beginRestore() : null;
      for (const image of archived) {
        if (existingIds.has(image.item.id)) {
          references[image.item.id] = image.item.id;
          const existingImage = existingById.get(image.item.id);
          if (existingImage && existingImage.name !== image.item.name) {
            // Existing names must survive a browser interruption before settings save.
            pendingRenames.push({ id: image.item.id, name: image.item.name });
          }
          continue;
        }
        const restored = await cardImages.uploadBytes(
          image.bytes,
          "Could not restore an archived card image.",
          activeRestoreSession || undefined,
        );
        createdIds.push(restored.id);
        references[image.item.id] = restored.id;
        if (image.item.name && image.item.name !== restored.id) {
          await cardImages.rename(restored.id, image.item.name);
        }
      }
      cardImages.invalidate();
      return references;
    };

    const remapImportedReferences = (
      plan: CardImageReferencePlan,
      references: Readonly<Record<string, string>>,
    ): void => {
      const remap = (buttons: readonly CardConfig[] = []): void => {
        for (const button of buttons) {
          const oldId = dependencies.imageId(button);
          const newId = oldId ? references[oldId] : undefined;
          if (newId) dependencies.setImageId(button, newId);
        }
      };
      remap(plan.buttons);
      for (const subpage of Object.values(plan.subpages || {})) remap(subpage?.buttons);
    };

    const commitRestore = async (): Promise<void> => {
      if (activeRestoreSession) await cardImages.commitRestore(activeRestoreSession);
      activeRestoreSession = null;
      // The controller calls commit only after configuration persistence. Retry
      // incomplete renames without repeating the durable image-session commit.
      while (pendingRenames.length) {
        const rename = pendingRenames[0]!;
        await cardImages.rename(rename.id, rename.name);
        pendingRenames.shift();
      }
      createdIds.length = 0;
    };

    const rollbackRestore = async (): Promise<void> => {
      let rollbackError: unknown;
      try {
        if (activeRestoreSession) {
          await cardImages.rollbackRestore(activeRestoreSession);
        } else {
          for (const id of createdIds) await cardImages.delete(id);
        }
      } catch (error) {
        rollbackError = error;
      }
      activeRestoreSession = null;
      createdIds.length = 0;
      pendingRenames.length = 0;
      cardImages.invalidate();
      if (rollbackError) throw rollbackError;
    };

    return {
      async stage() { references = await restoreArchiveEntries(entries); },
      remapImportedReferences(plan) {
        remapImportedReferences(plan, references);
        return references;
      },
      commit: commitRestore,
      rollback: rollbackRestore,
    };
  };
  return { createArchiveEntries, createRestore };
}
