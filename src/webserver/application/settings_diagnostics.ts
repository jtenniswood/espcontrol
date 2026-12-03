import type { ControlsFieldsFeature } from "./controls_fields";
import type { ControlsShellFeature } from "./controls_shell";

export const DIAGNOSTICS_HASH = "#diagnostics";
export const DIAGNOSTICS_CARD_ID = "sp-diagnostics-card";

async function requestDiagnostic(path: string, type: string, failure: string): Promise<Response> {
    const response = await fetch(path, { cache: "no-store" });
    const contentType = response.headers.get("Content-Type")?.split(";")[0];
    if (!response.ok) {
        const message = contentType === "text/plain" ? await response.text() : "";
        throw new Error(message || failure);
    }
    if (contentType !== type) throw new Error(failure);
    return response;
}

async function captureFrame(canvas: HTMLCanvasElement): Promise<Blob> {
    const failure = "The panel returned an invalid frame. Try capturing again.";
    const response = await requestDiagnostic("/display-test/frame", "application/octet-stream", failure);
    const geometry = response.headers.get("X-Frame-Geometry")?.split(",").map(Number);
    if (!geometry || geometry.length !== 3) throw new Error(failure);
    const [width, height, rotation] = geometry as [number, number, number];
    if (!Number.isInteger(width) || !Number.isInteger(height) || width < 1 || height < 1 ||
        width * height > 4096 * 4096) throw new Error(failure);

    const layout: Record<number, [number, number, number]> = {
        0: [0, 1, width],
        90: [width - 1, width, -1],
        180: [width * height - 1, -1, -width],
        270: [width * (height - 1), -width, 1],
    };
    const pixelOrder = layout[rotation];
    const pixels = new DataView(await response.arrayBuffer());
    if (!pixelOrder || pixels.byteLength !== width * height * 2) throw new Error(failure);

    // Undo the panel's rotation and expand RGB565 without resampling.
    const [first, across, down] = pixelOrder;
    const swap = rotation === 90 || rotation === 270;
    canvas.width = swap ? height : width;
    canvas.height = swap ? width : height;
    const context = canvas.getContext("2d");
    if (!context) throw new Error("The browser could not display a capture.");
    const image = context.createImageData(canvas.width, canvas.height);
    let offset = 0;
    for (let y = 0; y < canvas.height; y++) {
        let index = first + y * down;
        for (let x = 0; x < canvas.width; x++, index += across) {
            const color = pixels.getUint16(index * 2);
            image.data[offset++] = Math.round((color >> 11) * 255 / 31);
            image.data[offset++] = Math.round(((color >> 5) & 63) * 255 / 63);
            image.data[offset++] = Math.round((color & 31) * 255 / 31);
            image.data[offset++] = 255;
        }
    }
    context.putImageData(image, 0, 0);
    const png = await new Promise<Blob | null>(resolve => canvas.toBlob(resolve, "image/png"));
    if (!png) throw new Error("The browser could not create a PNG. Try capturing again.");
    return png;
}

export function buildDiagnosticsCard(
    makeCollapsibleCard: ControlsFieldsFeature["makeCollapsibleCard"],
    createActionButton: ControlsShellFeature["createActionButton"],
): HTMLElement {
    const body = document.createElement("div");
    body.id = "sp-diagnostics-body";
    const actions = document.createElement("div");
    actions.className = "sp-diagnostics-actions";
    actions.hidden = true;
    const capture = createActionButton("sp-action-btn sp-save-btn", "Capture current frame");
    const download = document.createElement("a");
    download.className = "sp-action-btn sp-cancel-btn";
    download.download = "espcontrol-screen.png";
    download.textContent = "Download capture";
    download.hidden = true;
    const logs = createActionButton("sp-action-btn sp-cancel-btn", "Export device logs");
    actions.append(capture, download, logs);

    const hint = document.createElement("p");
    hint.className = "sp-diagnostics-note";
    hint.textContent = "Wake the panel and open the view you want to capture.";
    hint.hidden = true;
    const status = document.createElement("p");
    status.className = "sp-diagnostics-status";
    status.setAttribute("role", "status");
    const preview = document.createElement("div");
    preview.className = "sp-diagnostics-preview";
    preview.hidden = true;
    const canvas = document.createElement("canvas");
    canvas.setAttribute("role", "img");
    canvas.setAttribute("aria-label", "Captured panel screen");
    const dimensions = document.createElement("p");
    dimensions.className = "sp-diagnostics-note sp-diagnostics-dimensions";
    dimensions.setAttribute("role", "status");
    preview.append(canvas, dimensions);
    body.append(hint, actions, status, preview);

    let checking = false;
    let supported = false;
    let busy = false;
    async function checkSupport(): Promise<void> {
        if (checking || supported) return;
        checking = true;
        status.textContent = "Checking diagnostics support…";
        try {
            const response = await requestDiagnostic("/api/v1/diagnostics", "application/json", "Diagnostics are unavailable on this firmware.");
            const capabilities = await response.json();
            capture.hidden = capabilities?.screen_capture !== true;
            logs.hidden = capabilities?.log_export !== true;
            supported = !capture.hidden || !logs.hidden;
            actions.hidden = !supported;
            hint.hidden = capture.hidden;
            status.textContent = supported ? "" : "Diagnostics are unavailable on this firmware.";
        } catch {
            status.textContent = "Diagnostics require a capture-enabled S3 development build.";
        } finally {
            checking = false;
        }
    }

    async function run(message: string, action: () => Promise<void>, failure: string): Promise<void> {
        if (busy) return;
        busy = true;
        capture.disabled = true;
        logs.disabled = true;
        status.removeAttribute("data-error");
        status.textContent = message;
        try {
            await action();
            status.textContent = "";
        } catch (error) {
            status.setAttribute("data-error", "");
            status.textContent = error instanceof Error ? error.message : failure;
        } finally {
            busy = false;
            capture.disabled = false;
            logs.disabled = false;
        }
    }

    capture.addEventListener("click", () => {
        void run("Capturing…", async () => {
            if (download.hasAttribute("href")) URL.revokeObjectURL(download.href);
            download.removeAttribute("href");
            download.hidden = true;
            preview.hidden = true;
            dimensions.textContent = "";
            download.href = URL.createObjectURL(await captureFrame(canvas));
            download.hidden = false;
            preview.hidden = false;
            dimensions.textContent = `${canvas.width} × ${canvas.height} pixels`;
        }, "Could not capture the screen. Try again.");
    });
    logs.addEventListener("click", () => {
        void run("Exporting logs…", async () => {
            const response = await requestDiagnostic("/api/v1/diagnostics/logs", "text/plain", "Could not export device logs.");
            const url = URL.createObjectURL(await response.blob());
            const link = document.createElement("a");
            link.href = url;
            link.download = "espcontrol-device-logs.txt";
            document.body.appendChild(link);
            link.click();
            link.remove();
            window.setTimeout(() => URL.revokeObjectURL(url), 1000);
        }, "Could not export device logs. Try again.");
    });

    const card: HTMLElement = makeCollapsibleCard("Diagnostics", body, true);
    card.id = DIAGNOSTICS_CARD_ID;
    const header = card.querySelector<HTMLElement>(".card-header")!;
    header.setAttribute("role", "button");
    header.setAttribute("aria-expanded", "false");
    header.setAttribute("aria-controls", body.id);
    header.tabIndex = 0;
    header.addEventListener("click", () => {
        const expanded = !card.classList.contains("collapsed");
        header.setAttribute("aria-expanded", String(expanded));
        if (expanded) void checkSupport();
    });
    header.addEventListener("keydown", (event) => {
        if (event.key === "Enter" || event.key === " ") {
            event.preventDefault();
            header.click();
        }
    });
    return card;
}
