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

async function decodeImage(file: Blob) {
  // Let the browser decode large photos before the first canvas draw.
  if (typeof createImageBitmap === "function") {
    try {
      const bitmap = await createImageBitmap(file);
      return { image: bitmap, width: bitmap.width, height: bitmap.height, release: () => bitmap.close() };
    } catch {
      // Some browsers only support a subset of image formats as bitmaps.
    }
  }
  const source = new Image();
  const objectUrl = URL.createObjectURL(file);
  try {
    await new Promise<void>((resolve, reject) => {
      source.onload = () => resolve();
      source.onerror = () => reject(new Error("Could not read that image."));
      source.src = objectUrl;
    });
    return { image: source, width: source.naturalWidth, height: source.naturalHeight,
      release: () => URL.revokeObjectURL(objectUrl) };
  } catch (error) {
    URL.revokeObjectURL(objectUrl);
    throw error;
  }
}

function resizeSquare(image: CanvasImageSource, width: number, height: number, size: number) {
  const side = Math.min(width, height);
  const canvas = document.createElement("canvas");
  canvas.width = canvas.height = size;
  const context = canvas.getContext("2d");
  if (!context) throw new Error("Could not optimize that image.");
  context.imageSmoothingEnabled = true;
  context.imageSmoothingQuality = "high";
  context.drawImage(image, (width - side) / 2, (height - side) / 2, side, side, 0, 0, size, size);
  return canvas;
}

export async function optimizeCardImage(
  file: Blob, { targetSize, maxBytes, minimumQuality }: CardImageOptimizationOptions,
): Promise<OptimizedCardImage> {
  if (!file?.type?.startsWith("image/")) throw new Error("Choose an image file.");
  const { image, width, height, release } = await decodeImage(file);
  let canvas: HTMLCanvasElement;
  try {
    const side = Math.min(width, height);
    if (!side) throw new Error("Could not read that image.");
    const size = side < targetSize ? Math.min(200, targetSize) : targetSize;
    // Finish large reductions with an exact 2:1 pass to smooth fine lines
    // and lettering. The intermediate canvas never exceeds 512 x 512.
    const first = side > size * 2 ? size * 2 : size;
    canvas = resizeSquare(image, width, height, first);
    if (first > size) canvas = resizeSquare(canvas, first, first, size);
  } finally {
    release();
  }

  // Use finer steps near the high end for cover lettering. Skip the
  // closest retries when a JPEG is far over the panel's limit.
  // Always encode from the same pixels, never from the previous JPEG.
  let oversized = false;
  for (const candidate of [0.92, 0.88, 0.83, 0.8, 0.72, 0.64, 0.56, 0.48, minimumQuality]) {
    if (oversized && (candidate === 0.88 || candidate === 0.8)) continue;
    const quality = Math.max(minimumQuality, candidate);
    const blob = await encodeJpeg(canvas, quality);
    if (!blob.size || blob.type !== "image/jpeg") throw new Error("Could not optimize that image.");
    if (blob.size <= maxBytes) {
      return Object.assign(blob, {
        optimizedWidth: canvas.width,
        optimizedHeight: canvas.height,
        optimizedQuality: quality,
      });
    }
    oversized = blob.size > maxBytes * 1.25;
    if (quality <= minimumQuality) break;
  }
  throw new Error("Image is still too large after browser optimization.");
}
