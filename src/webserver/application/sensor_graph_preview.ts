import type { CardConfig } from "../contracts/types";
import { sizeColSpan, sizeRowSpan } from "../model/grid";
import { normalizedSensorGraph } from "../model/sensor_graph";
import type { DeviceConfig } from "../state/types";

// A rhythm of changes and one interruption, sampled at the selected window's
// resolution. The editor uses sample data, independent of panel history.
const sampleTrend = [.27, .23, .34, .26, .52, .78, .59, .48, .31, null, null, .52, .61, .56, .68, .65];

export function sensorGraphPreview(card: CardConfig, size: number) {
    const graph = normalizedSensorGraph(card.options, card.precision);
    if (!graph) return null;
    const precision = Math.min(2, Math.max(0, Number.parseInt(card.precision, 10) || 0));
    const axes = sizeColSpan(size) >= 2 && sizeRowSpan(size) >= 2;
    const [hours, shape, color, lower, upper] = graph.split("/");
    const bars = shape === "bars";
    const intervals = hours === "1" ? 60 : 72;
    const fixed = lower !== "";
    let low = fixed ? Math.fround(Number(lower)) : bars ? -20 : 0;
    let high = fixed ? Math.fround(Number(upper)) : bars ? 20 : 40;
    const samples = Array.from({ length: intervals + 1 }, (_, i) => {
        const index = i * (sampleTrend.length - 1) / intervals;
        const at = Math.floor(index);
        const from = sampleTrend[at], to = sampleTrend[Math.min(at + 1, sampleTrend.length - 1)];
        if (from == null || to == null) return null;
        const fraction = from + (to - from) * (index - at);
        return Math.fround(low + fraction * (high - low));
    });
    if (!fixed) {
        const values = samples.filter(value => value !== null);
        if (bars) values.push(0);
        const min = Math.min(...values), max = Math.max(...values);
        const mid = (min + max) / 2;
        const half = Math.max((max - min) * .55, 10 ** -precision);
        low = mid - half;
        high = mid + half;
    }
    return {
        hours, bars, color: color ? "#" + color : "currentColor", intervals, samples, low, high, precision, axes,
        value: samples[intervals]!.toFixed(precision),
        html: '<span class="sp-graph-preview" aria-hidden="true"><svg></svg></span>',
    };
}

type GraphPreview = NonNullable<ReturnType<typeof sensorGraphPreview>>;

function drawPreview(svg: SVGSVGElement, graph: GraphPreview, width: number, height: number, fontSize: number) {
    const { hours, bars, color, intervals, samples, low, high, precision } = graph;
    const stroke = height > 80 ? 3 : 2;
    let left = stroke, right = width - stroke - 1;
    let top = stroke + 1, bottom = height - stroke - 2;
    const fontHeight = Math.round(fontSize * 1.2);
    const axes = fontHeight > 0 && height >= 5 * fontHeight && width >= 10 * fontHeight;
    const captions: string[] = [];
    const grid: string[] = [];
    if (axes) {
        const margin = 4 * fontHeight;
        const start = left;
        left += margin;
        top += Math.floor(fontHeight / 2);
        bottom -= Math.floor(fontHeight * 3 / 2);
        for (let i = 0; i <= 2; ++i) {
            const y = bottom - Math.floor((bottom - top) * i / 2);
            const label = (low + (high - low) * i / 2).toFixed(precision);
            grid.push(`M${left} ${y}H${right}`);
            if (label.length <= 7)
                captions.push(`<text x="${start + margin - 6}" y="${y}" dominant-baseline="central" text-anchor="end">${label}</text>`);
        }
        captions.push(`<text x="${left}" y="${bottom + 4 + fontSize}">-${hours}h</text>`,
            `<text x="${right}" y="${bottom + 4 + fontSize}" text-anchor="end">0h</text>`);
    }

    const barWidth = bars ? Math.max(1, Math.floor((right - left + 1) / (intervals + 1)) - 2) : stroke;
    if (bars) {
        left += Math.floor(barWidth / 2);
        right -= Math.floor(barWidth / 2);
    }
    const yAt = (value: number) => bottom - Math.round(Math.max(0, Math.min(1, (value - low) / (high - low))) * (bottom - top));
    const baseline = yAt(0);
    const segments: string[] = [];
    const points: string[] = [];
    let connected = false;
    samples.forEach((value, index) => {
        if (value === null) {
            connected = false;
            return;
        }
        const x = right - Math.floor((intervals - index) * (right - left) / intervals);
        const y = yAt(value);
        if (bars) {
            segments.push(`M${x} ${y}V${y === baseline ? y + 1 : baseline}`);
        } else {
            segments.push(`${connected ? "L" : "M"}${x} ${y}`);
            const endpoint = index === intervals;
            if (endpoint || (!connected && samples[index + 1] === null))
                points.push(`<circle cx="${x}" cy="${y}" r="${stroke}"${endpoint ? ' class="sp-graph-latest"' : ""}/>`);
        }
        connected = true;
    });
    svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
    svg.innerHTML = (axes ? `<path class="sp-graph-grid" d="${grid.join("")}" fill="none" stroke="currentColor" stroke-opacity=".2"/>` +
        `<g class="sp-graph-axes" fill="currentColor" fill-opacity=".8" font-size="${fontSize}">${captions.join("")}</g>` : "") +
        `<path class="sp-graph-series" d="${segments.join("")}" fill="none" stroke="${color}" stroke-width="${barWidth}"` +
        (bars ? "" : ' stroke-linejoin="round" stroke-linecap="round"') + "/>" +
        (points.length ? `<g fill="${color}">${points.join("")}</g>` : "");
}

// Measure the flex space between the number and the label in panel pixels.
// One observer covers both root and subpage previews, including resize.
export function createSensorGraphPreviewLayout(
    document: Document,
    config: Pick<DeviceConfig, "displayWidth" | "displayHeight">,
    isPortraitRotation: () => boolean,
) {
    const view = document.defaultView;
    const previews = new WeakMap<Element, GraphPreview>();
    function draw(element: Element, bounds: DOMRectReadOnly) {
        const graph = previews.get(element);
        if (!graph || !view || !element.isConnected) return;
        const svg = element.querySelector("svg")!;
        const pixels = isPortraitRotation() ? config.displayHeight : config.displayWidth;
        const screen = element.closest<HTMLElement>(".sp-screen");
        const scale = screen && pixels ? screen.clientWidth / pixels : 1;
        if (scale <= 0) return;
        const width = Math.floor(bounds.width / scale);
        const height = Math.floor(bounds.height / scale) - 3;
        if (width < 36 || height < 14) {
            svg.replaceChildren();
            return;
        }
        const fontSize = graph.axes ? parseFloat(view.getComputedStyle(element).fontSize) / scale : 0;
        drawPreview(svg, graph, width, height, fontSize);
    }
    const Observer = view && (view as Window & typeof globalThis).ResizeObserver;
    let observer: ResizeObserver | null = null;
    const graphElement = (card: HTMLElement) => card.querySelector<HTMLElement>(".sp-graph-preview");
    return {
        observe(card: HTMLElement, graph: GraphPreview) {
            const element = graphElement(card);
            if (!element) return;
            previews.set(element, graph);
            if (!Observer) return draw(element, element.getBoundingClientRect());
            // The first observation runs after grid layout. Drawing synchronously
            // here would force a layout and duplicate the SVG for every card.
            observer ??= new Observer(entries => {
                for (const entry of entries) draw(entry.target, entry.contentRect);
            });
            observer.observe(element);
        },
        unobserve(card: HTMLElement) {
            const element = observer && graphElement(card);
            if (element) observer?.unobserve(element);
        },
        disconnect() {
            observer?.disconnect();
        },
    };
}
