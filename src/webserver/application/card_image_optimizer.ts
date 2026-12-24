import type { CardImageOptimizationOptions, OptimizedCardImage } from "../features/card_images";

async function encodeJpeg(canvas: HTMLCanvasElement, quality: number): Promise<Blob> {
  if (canvas.toBlob) {
    return new Promise((resolve, reject) => {
      canvas.toBlob(blob => {
        if (blob) resolve(blob);
        else reject(new Error("Could not optimize that image."));
      }, "image/jpeg", quality);
    });
  }
  const data = canvas.toDataURL("image/jpeg", quality);
  const raw = atob(data.substring(data.indexOf(",") + 1));
  const bytes = new Uint8Array(raw.length);
  for (let index = 0; index < raw.length; index++) bytes[index] = raw.charCodeAt(index);
  return new Blob([bytes], { type: "image/jpeg" });
}

export async function optimizeCardImage(
  file: Blob, { targetSize, maxBytes, minimumQuality }: CardImageOptimizationOptions,
): Promise<OptimizedCardImage> {
  if (!file?.type?.startsWith("image/")) throw new Error("Choose an image file.");
  const source = new Image();
  const objectUrl = URL.createObjectURL(file);
  const canvas = document.createElement("canvas");
  try {
    await new Promise<void>((resolve, reject) => {
      source.onload = () => resolve();
      source.onerror = () => reject(new Error("Could not read that image."));
      source.src = objectUrl;
    });
    const side = Math.min(source.naturalWidth, source.naturalHeight);
    if (!side) throw new Error("Could not read that image.");
    // Crop the source before scaling. Keep the smaller decode size for
    // low-resolution originals where upscaling would add no detail.
    const size = side < targetSize ? Math.min(200, targetSize) : targetSize;
    canvas.width = canvas.height = size;
    const context = canvas.getContext("2d");
    if (!context) throw new Error("Could not optimize that image.");
    context.imageSmoothingEnabled = true;
    context.imageSmoothingQuality = "high";
    context.drawImage(source, (source.naturalWidth - side) / 2, (source.naturalHeight - side) / 2,
      side, side, 0, 0, size, size);
  } finally {
    URL.revokeObjectURL(objectUrl);
  }

  // Preserve fine artwork and lettering when the first encode fits. Each
  // retry uses the original canvas so JPEG artefacts never accumulate.
  for (let quality = 0.88; ; quality = Math.max(minimumQuality, quality - 0.08)) {
    const blob = await encodeJpeg(canvas, quality);
    if (!blob.size || blob.type !== "image/jpeg") throw new Error("Could not optimize that image.");
    if (blob.size <= maxBytes) {
      return Object.assign(blob, {
        optimizedWidth: canvas.width,
        optimizedHeight: canvas.height,
        optimizedQuality: quality,
      });
    }
    if (quality <= minimumQuality) throw new Error("Image is still too large after browser optimization.");
  }
}
