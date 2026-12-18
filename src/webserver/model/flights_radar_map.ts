import { decodeBase64, encodeBase64 } from "./panel_config";

export const RADAR_MAP_RANGE = "25";
const SIDE = 72;
const ENCODED_LENGTH = SIDE * SIDE / 3;

export function validRadarMapEntity(value: string): boolean {
  return value.length <= 128 && /^(image|camera)\.[a-z0-9_]+$/.test(value);
}

export function validRadarMap(value: string): boolean {
  return value.length === ENCODED_LENGTH && /^[A-Za-z0-9_-]+$/.test(value);
}

export function encodeRadarMap(rgba: Uint8ClampedArray): string {
  const pixels = new Uint8Array(SIDE * SIDE / 4);
  for (let index = 0; index < SIDE * SIDE; index++) {
    const offset = index * 4;
    const luminance = rgba[offset]! * 0.2126 + rgba[offset + 1]! * 0.7152 + rgba[offset + 2]! * 0.0722;
    const ink = Math.round((255 - luminance) / 85);
    const byteIndex = index >> 2;
    pixels[byteIndex] = pixels[byteIndex]! | (ink << (6 - (index % 4) * 2));
  }
  return encodeBase64(pixels).replace(/\+/g, "-").replace(/\//g, "_");
}

export async function readRadarMap(file: File): Promise<string> {
  if (!["image/png", "image/jpeg", "image/webp"].includes(file.type) || file.size > 10 * 1024 * 1024)
    throw new Error("Choose a square PNG, JPEG or WebP image under 10 MB.");
  const bitmap = await createImageBitmap(file);
  try {
    if (bitmap.width !== bitmap.height) throw new Error("Choose a square map image.");
    const context = createMapCanvas();
    context.fillStyle = "white";
    context.fillRect(0, 0, SIDE, SIDE);
    context.drawImage(bitmap, 0, 0, SIDE, SIDE);
    return encodeRadarMap(context.getImageData(0, 0, SIDE, SIDE).data);
  } finally {
    bitmap.close();
  }
}

export function radarMapPreview(value: string): string {
  if (!validRadarMap(value)) return "";
  const context = createMapCanvas();
  const pixels = decodeBase64(value.replace(/-/g, "+").replace(/_/g, "/"));
  const image = context.createImageData(SIDE, SIDE);
  for (let index = 0; index < SIDE * SIDE; index++) {
    image.data[index * 4 + 3] = ((pixels[index >> 2]! >> (6 - (index % 4) * 2)) & 3) * 85;
  }
  context.putImageData(image, 0, 0);
  return context.canvas.toDataURL();
}

function createMapCanvas(): CanvasRenderingContext2D {
  const canvas = document.createElement("canvas");
  canvas.width = canvas.height = SIDE;
  const context = canvas.getContext("2d");
  if (!context) throw new Error("Map images are unavailable in this browser.");
  return context;
}
