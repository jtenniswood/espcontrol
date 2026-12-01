// Match the firmware's fourth-power corner mask, including browsers that
// cannot draw CSS corner-shape. Coordinates stay in the card's own pixels.
function cornerPoint(extent: number, angle: number, exponent: number): [number, number] {
    return [extent * (1 - Math.cos(angle) ** exponent),
        extent * (1 - Math.sin(angle) ** exponent)];
}

export function continuousCornerPath(width: number, height: number, radius: number): string {
    if (![width, height, radius].every(Number.isFinite) || radius <= 0 || width < radius * 4 || height < radius * 4) return "";
    const extent = radius * 2;
    const point = (step: number) => cornerPoint(extent, step * Math.PI / 64, .5);
    const coordinate = (value: number) => value.toFixed(3);
    let path = `M ${coordinate(extent)} 0 L ${coordinate(width - extent)} 0`;
    const line = (x: number, y: number) => { path += ` L ${coordinate(x)} ${coordinate(y)}`; };
    for (let i = 31; i >= 0; --i) { const [x, y] = point(i); line(width - x, y); }
    line(width, height - extent);
    for (let i = 1; i <= 32; ++i) { const [x, y] = point(i); line(width - x, height - y); }
    line(extent, height);
    for (let i = 31; i >= 0; --i) { const [x, y] = point(i); line(x, height - y); }
    line(0, extent);
    for (let i = 1; i <= 32; ++i) { const [x, y] = point(i); line(x, y); }
    return path + " Z";
}

function resizeHandleShape(radius: number, continuous: boolean, largeCurve: boolean): { size: number; path: string } {
    const inset = 7;
    const extent = continuous ? radius * 2 : radius;
    const exponent = continuous ? .5 : 1;
    const point = (angle: number): [number, number] => {
        if (extent <= inset) return [inset, inset];
        const [x, y] = cornerPoint(extent, angle, exponent);
        const nx = Math.cos(angle) ** (2 - exponent);
        const ny = Math.sin(angle) ** (2 - exponent);
        const offset = inset / Math.hypot(nx, ny);
        return [x + nx * offset, y + ny * offset];
    };
    const middle = point(Math.PI / 4);
    const half = [middle];
    // Trace an equal length on each side of the diagonal, extending along
    // the straight edges when the configured corner is small.
    const halfLength = continuous && largeCurve ? 24 : 18;
    let remaining = halfLength;
    let last = middle;
    for (let step = 15; step >= -1 && remaining > 0; step--) {
        const next: [number, number] = step >= 0 ? point(step * Math.PI / 64) : [inset, Math.max(inset, extent) + halfLength];
        const [x, y] = last;
        const dx = next[0] - x;
        const dy = next[1] - y;
        const distance = Math.hypot(dx, dy);
        if (!distance) continue;
        const fraction = Math.min(1, remaining / distance);
        last = [x + dx * fraction, y + dy * fraction];
        half.push(last);
        remaining -= distance;
    }
    const extentOfMark = Math.max(...half.flat());
    const size = Math.ceil(Math.max(32, extentOfMark + 3, 2 * middle[0]));
    // The hit target sits 2px inside the card's bottom and right edges.
    const local = (x: number, y: number) => `${(size + 2 - x).toFixed(2)} ${(size + 2 - y).toFixed(2)}`;
    const path = [...half.slice(1).reverse().map(([x, y]) => local(y, x)), ...half.map(([x, y]) => local(x, y))];
    return { size, path: `M ${path.join(" L ")}` };
}

interface PreviewCorners {
    radius: number;
    emptyRadius: number;
    enabled: boolean;
    largeCurve: boolean;
    refresh(): void;
}

const previews = new WeakMap<HTMLElement, PreviewCorners>();

export function syncPreviewCorners(screen: HTMLElement, radius: number, emptyRadius: number, enabled: boolean, largeCurve = false): void {
    let corners = previews.get(screen);
    if (!corners) {
        let cards = new Set<HTMLElement>();
        const cache = new Map<string, { clip: string; edge: string; handle: ReturnType<typeof resizeHandleShape> }>();
        const edges = new WeakMap<SVGSVGElement, string>();
        const refresh = () => {
            const next = new Set(screen.querySelectorAll<HTMLElement>(".sp-btn,.sp-empty-cell"));
            for (const card of cards) if (!next.has(card)) resize?.unobserve(card);
            for (const card of next) if (!cards.has(card)) resize?.observe(card);
            cards = next;
            const screenWidth = screen.clientWidth;
            for (const card of cards) {
                const style = getComputedStyle(card);
                const empty = card.classList.contains("sp-empty-cell");
                const nominal = (empty ? settings.emptyRadius : settings.radius) * screenWidth / 100;
                const borderBox = (size: string, extras: string[]) => parseFloat(size) +
                    (style.boxSizing === "border-box" ? 0 : extras.reduce((sum, value) => sum + parseFloat(value || "0"), 0));
                const width = borderBox(style.width, [style.paddingLeft, style.paddingRight, style.borderLeftWidth, style.borderRightWidth]);
                const height = borderBox(style.height, [style.paddingTop, style.paddingBottom, style.borderTopWidth, style.borderBottomWidth]);
                if (!(width > 0 && height > 0)) continue;
                const key = `${width}:${height}:${nominal}:${settings.enabled}:${settings.largeCurve}:${empty}`;
                let shape = cache.get(key);
                if (shape === undefined) {
                    const path = settings.enabled ? continuousCornerPath(width, height, nominal) : "";
                    const edge = path ? `<path d="${path}"/>` : `<rect width="${width}" height="${height}" rx="${nominal}"/>`;
                    const radius = Math.min(nominal, width / 2, height / 2);
                    shape = { clip: path ? `path("${path}")` : "", edge, handle: resizeHandleShape(radius, !!path, settings.largeCurve) };
                    if (cache.size >= 64) cache.clear();
                    cache.set(key, shape);
                }
                if (card.style.clipPath !== shape.clip) card.style.clipPath = shape.clip;
                const handle = card.querySelector<SVGSVGElement>(":scope > .sp-resize-handle > svg");
                const mark = handle?.querySelector("path");
                if (handle && mark && mark.getAttribute("d") !== shape.handle.path) {
                    card.style.setProperty("--resize-hit-size", `${shape.handle.size}px`);
                    handle.setAttribute("viewBox", `0 0 ${shape.handle.size} ${shape.handle.size}`);
                    mark.setAttribute("d", shape.handle.path);
                }
                let outline = card.querySelector<SVGSVGElement>(":scope > .sp-card-outline");
                if (!outline) {
                    outline = document.createElementNS("http://www.w3.org/2000/svg", "svg");
                    outline.classList.add("sp-card-outline");
                    outline.setAttribute("aria-hidden", "true");
                    outline.setAttribute("focusable", "false");
                    outline.setAttribute("preserveAspectRatio", "none");
                    card.appendChild(outline);
                }
                const viewBox = `0 0 ${width} ${height}`;
                if (outline.getAttribute("viewBox") !== viewBox) outline.setAttribute("viewBox", viewBox);
                // Half the centered 4px stroke is clipped by the same card edge,
                // leaving an even 2px inner outline above all card content.
                if (edges.get(outline) !== shape.edge) {
                    outline.innerHTML = shape.edge;
                    edges.set(outline, shape.edge);
                }
            }
        };
        const settings: PreviewCorners = { radius, emptyRadius, enabled, largeCurve, refresh };
        const resize = typeof ResizeObserver === "undefined" ? null : new ResizeObserver(refresh);
        resize?.observe(screen);
        new MutationObserver(refresh).observe(screen, { childList: true, subtree: true, attributes: true, attributeFilter: ["class"] });
        corners = settings;
        previews.set(screen, corners);
    }
    corners.radius = radius;
    corners.emptyRadius = emptyRadius;
    corners.enabled = enabled;
    corners.largeCurve = largeCurve;
    corners.refresh();
}
