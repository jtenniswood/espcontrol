import { optimizeCardImage } from "./card_image_optimizer";
import type { CardConfig } from "../contracts/types";
import { state } from "../state/app_instance";
import type { ApplicationLayoutState } from "./application_context";
import type { ApplicationApiFeature } from "./api";
import type { ConfigPersistenceFeature } from "./config_post_api";
import {
  createCardImageBackupAssetProvider,
  createCardImagesFeature,
  CardImageStorageUnavailableError,
  deleteCardImageConfigurationFirst,
  deleteCardImageWithDeviceTransaction,
  type CardImageHttpRequest,
} from "../features/card_images";
import {
  cardBackgroundImage,
  cardImageUrl,
  normalizeCardBackgroundImageId,
  setCardBackgroundImage,
} from "./config_option_core";

export interface CardImageServiceDependencies {
  readonly layout: ApplicationLayoutState;
  readonly requestApi: Pick<ApplicationApiFeature,
    "postQueueIdle" | "resetPostQueueError" | "postQueueHadError">;
  readonly persistence: Pick<ConfigPersistenceFeature, "clearCardImageReferences">;
  fetch(url: string, request?: RequestInit): Promise<Response>;
  renderPreview(): void;
  renderButtonSettings(): void;
}

export function createCardImageService(dependencies: CardImageServiceDependencies) {
  // Keep the small panels' decode footprint. Larger panels benefit from
  // more source pixels for wide cards and artwork with lettering.
  const { displayWidth = 0, displayHeight = 0 } = dependencies.layout.config;
  const targetSize = Math.max(displayWidth, displayHeight) > 480 ? 256 : 200;
  const uploadMaxBytes = 45 * 1024;
  const minimumQuality = 0.42;
  const maxActiveBackgrounds = Math.max(
    0,
    Number.parseInt(String(dependencies.layout.config.cardBackgroundImageLimit || dependencies.layout.numSlots), 10) || 0,
  );
  const cardImages = createCardImagesFeature({
    maxActiveBackgrounds,
    optimize: optimizeCardImage,
    fetch: (url: string, request?: CardImageHttpRequest) =>
      dependencies.fetch(url, request as RequestInit),
    normalizeId: normalizeCardBackgroundImageId,
    imageUrl: cardImageUrl,
    targetSize: () => targetSize,
    uploadMaxBytes: () => uploadMaxBytes,
    minimumQuality: () => minimumQuality,
  });
  const backupAssetProvider = createCardImageBackupAssetProvider(cardImages, {
    normalizeId: normalizeCardBackgroundImageId,
    imageId: cardBackgroundImage,
    setImageId: (button, id) => { setCardBackgroundImage(button, id); },
  });

  const usageCounts = (): ReadonlyMap<string, number> => {
    const counts = new Map<string, number>();
    const countButtons = (buttons: readonly CardConfig[] = []) => {
      buttons.forEach((button) => {
        const id = cardBackgroundImage(button);
        if (id) counts.set(id, (counts.get(id) || 0) + 1);
      });
    };
    countButtons(state.buttons);
    Object.values(state.subpages || {}).forEach(subpage => countButtons(subpage?.buttons));
    return counts;
  };

  const rerender = () => {
    dependencies.renderPreview();
    dependencies.renderButtonSettings();
  };

  let pendingDeletion: Promise<boolean> | null = null;
  const deleteSafely = async (value: unknown): Promise<boolean> => {
    const id = normalizeCardBackgroundImageId(value);
    if (!id) throw new Error("Invalid card image ID.");
    await cardImages.list(true);
    const info = cardImages.info();
    if (info.requiresUsbFlash) throw new CardImageStorageUnavailableError();
    if (!info.available) throw new Error("Could not access card image storage. Reload the page and try again.");
    if (cardImages.info().referenceTransactions) {
      return deleteCardImageWithDeviceTransaction({
        waitForPendingPosts: dependencies.requestApi.postQueueIdle,
        resetPostError: dependencies.requestApi.resetPostQueueError,
        deleteImage: () => cardImages.delete(id),
        clearLocalReferences: () => { dependencies.persistence.clearCardImageReferences(id, false); },
        rerender,
      });
    }
    const deleted = await deleteCardImageConfigurationFirst({
      waitForPendingPosts: dependencies.requestApi.postQueueIdle,
      resetPostError: dependencies.requestApi.resetPostQueueError,
      clearReferences: () => dependencies.persistence.clearCardImageReferences(id),
      postsHadError: dependencies.requestApi.postQueueHadError,
      deleteImage: () => cardImages.delete(id),
      rerender,
    });
    rerender();
    return deleted;
  };

  return {
    feature: cardImages,
    backupAssetProvider,
    maxActiveBackgrounds,
    list: (force?: boolean) => cardImages.list(!!force),
    info: () => cardImages.info(),
    usageCounts,
    countUsage: (value: unknown) => usageCounts().get(normalizeCardBackgroundImageId(value)) || 0,
    resize: (file: Blob) => cardImages.resize(file),
    upload: (file: Blob) => cardImages.upload(file),
    rename: (id: unknown, name: unknown) => cardImages.rename(id, name),
    delete: (id: unknown) => cardImages.delete(id),
    get pendingDeletion() { return pendingDeletion; },
    deleteSafely(value: unknown) {
      if (pendingDeletion) return Promise.reject(new Error("An image is already being deleted."));
      pendingDeletion = deleteSafely(value).finally(() => { pendingDeletion = null; });
      return pendingDeletion;
    },
  };
}

export type CardImageService = ReturnType<typeof createCardImageService>;
