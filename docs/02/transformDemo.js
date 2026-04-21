// @ts-check
/*
 * Self-contained deformation demos for Workbook07 1-deform.
 * Implementation by GitHub Copilot using GPT-5.3-Codex, directed by Gleicher.
 */

/**
 * @typedef {{
 *   points: number[][],
 *   fill?: string,
 *   stroke?: string,
 *   lineWidth?: number,
 *   closed?: boolean
 * }} CharacterPart
 */

const SIMPLE_OCTOPUS_MAIN_PATH =
    "M906.4456,89.3981 c201.0077-104.258,412.7543,30.0585,470.6719,190.6148 c62.9608,174.5369-6.3352,332.0576-128.3406,459.4916 c-11.0138,11.5037-20.114,24.7964-26.3235,39.462 c-51.7435,122.2065,135.5568,193.6363,172.2593,153.5354 C1502.2,815.062,1628.5012,632.4684,1733.4204,659.7761 c107.0376,27.8591,161.2894,92.3749,153.9581,148.093 c-4.9791,60.7704-53.0498,97.573-112.9026,49.8531 c-34.9395-27.8568-69.7539-60.9485-96.7737-27.8591 c-101.1725,123.8996-182.5503,252.198-304.9836,272.7257 c-64.0801,10.3138-121.0568-4.3906-174.3345-32.1241 c-8.6268-4.4907-17.7826,4.8591-13.0525,13.3572 c131.5625,236.3662,130.3396,421.9041-60.4122,534.8932 c-142.228,71.847-177.4183-79.9116-115.8351-115.8352 c157.1691-91.682,113.0027-201.364-6.4799-403.3151 c-3.6139-6.1083-12.9305-3.7119-13.1823,3.381 c-11.9108,335.5741-171.0087,535.8892-387.9601,549.4934 c-86.8468,5.4458-107.7707-123.1665-45.4543-156.8906 c182.3632-98.6907,287.382-88.7098,270.8848-463.161 c-0.5987-13.5891-15.3946-21.7315-27.1987-14.9725 c-93.001,53.2518-193.4701,84.9271-303.8031,88.1064 c-108.1587,8.3197-169.4785,50.342-150.2924,150.2924 c16.8621,61.5833,120.2339,112.9026,65.2489,186.9491 c-43.988,42.033-105.2579,53.9321-149.5593,0 c-118.0345-143.6942-123.8996-286.6553,16.1289-436.9477 c78.7263-84.4969,367.763-53.7574,431.2761-121.1733 c7.2851-7.7328-0.3257-20.1495-10.628-17.5549 c-179.1239,45.1121-247.9651-40.1187-350.2672-85.6107 c-56.3414-25.054-102.4397,4.2863-108.5038,49.8531 c1.1373,101.3867-57.2051,162.8012-131.9641,95.3074 C27.2325,854.3234,53.3225,741.3641,123.4588,670.04 c101.3829-103.0997,213.4241-69.8337,353.3705,11.7302 c119.5008,69.6477,274.192,34.4573,262.4619-54.2519 C720.3464,484.2487,746.1564,172.5364,906.4456,89.3981z";

const SIMPLE_OCTOPUS_EYE1_PATH =
    "M987.0703,495.0731c-12.9601,0-24.8177-8.6587-28.3159-21.7764c-13.6818-51.3122-27.6844-56.2193-27.8176-56.2365 c-7.6492-1.0109-28.9201,20.3173-40.5629,40.7262c-8.0229,14.067-25.9346,18.9698-40.0016,10.9426 c-14.0684-8.0244-18.9684-25.9346-10.9426-40.0016c7.3314-12.8542,46.5583-76.6354,99.0461-69.831 c52.2802,6.7758,70.8491,76.4063,76.949,99.2881c4.1726,15.6493-5.129,31.7181-20.7797,35.8906 C992.1163,494.7509,989.5732,495.0731,987.0703,495.0731z";

const SIMPLE_OCTOPUS_EYE2_PATH =
    "M1224.5941,595.7501c-15.244,0-28.1168-11.7932-29.2194-27.2376c-4.2471-59.4468-17.8931-68.6196-18.0305-68.6855 c-6.2632-1.104-26.9141,13.2938-41.2445,31.141c-10.1293,12.6065-28.5721,14.6641-41.1958,4.5735 c-12.6294-10.0949-14.7314-28.4791-4.668-41.1342c8.8405-11.113,55.4288-65.7802,104.5316-50.5776 c51.6429,15.9901,57.2617,94.6544,59.1089,120.5046c1.1542,16.1547-11.0055,30.1859-27.1603,31.34 C1226.0031,595.7243,1225.2958,595.7501,1224.5941,595.7501z";

const SIMPLE_OCTOPUS_MOUTH_PATH =
    "M1021.602,724.4637c-19.1589,0-37.1808-3.627-53.9684-10.8868c-49.0426-21.2122-67.4712-65.0098-69.4114-69.9341 c-9.7383-31.1539,37.1822-57.5467,54.5698-21.4957l-0.1088-0.2706c0.0759,0.1833,7.8297,18.3699,26.0993,31.0966 c23.6894,16.5013,55.3917,17.0296,94.2277,1.5536c15.0493-5.9911,32.1033,1.3445,38.0972,16.391 c5.9939,15.045-1.3431,32.1018-16.3895,38.0957C1068.869,719.3103,1044.4323,724.4637,1021.602,724.4637z";

/**
 * Sample an SVG path into point coordinates, then normalize to local demo space.
 *
 * @param {string} d
 * @param {number} stepPx
 * @returns {number[][]}
 */
function sampleSimpleOctopusPath(d, stepPx) {
    const NS = "http://www.w3.org/2000/svg";
    const svg = document.createElementNS(NS, "svg");
    const path = document.createElementNS(NS, "path");
    path.setAttribute("d", d);
    svg.appendChild(path);

    // Keep detached from layout while still using SVG geometry APIs.
    svg.style.position = "absolute";
    svg.style.width = "0";
    svg.style.height = "0";
    svg.style.opacity = "0";
    document.body.appendChild(svg);

    const total = path.getTotalLength();
    const count = Math.max(48, Math.ceil(total / stepPx));

    // simple-octopus.svg viewBox is 0 0 1946 1705.2141
    const cx = 973;
    const cy = 852.60705;
    const scale = 0.15;

    const pts = [];
    for (let i = 0; i < count; i++) {
        const t = i / count;
        const p = path.getPointAtLength(t * total);
        pts.push([(p.x - cx) * scale, (p.y - cy) * scale]);
    }

    svg.remove();
    return pts;
}

/** @type {CharacterPart[]} */
const SIMPLE_CHARACTER_PARTS = [
    {
        points: sampleSimpleOctopusPath(SIMPLE_OCTOPUS_MAIN_PATH, 20),
        stroke: "#1976d2",
        lineWidth: 2.2,
        closed: true
    },
    {
        points: sampleSimpleOctopusPath(SIMPLE_OCTOPUS_EYE1_PATH, 10),
        fill: "#1976d2",
        closed: true
    },
    {
        points: sampleSimpleOctopusPath(SIMPLE_OCTOPUS_EYE2_PATH, 10),
        fill: "#1976d2",
        closed: true
    },
    {
        points: sampleSimpleOctopusPath(SIMPLE_OCTOPUS_MOUTH_PATH, 10),
        fill: "#1976d2",
        closed: true
    }
];

/** @type {CharacterPart[]} */
let CURRENT_CHARACTER_PARTS = SIMPLE_CHARACTER_PARTS;

/** @type {CharacterPart[] | null} */
let GINGERBREAD_CHARACTER_PARTS = null;

/**
 * Draw the simplified character with an arbitrary point mapper.
 *
 * @param {CanvasRenderingContext2D} context
 * @param {(x:number, y:number) => number[]} mapPoint
 * @param {number} edgeSteps
 */
function drawCharacter(context, mapPoint, edgeSteps = 1) {
    for (const part of CURRENT_CHARACTER_PARTS) {
        const pts = part.points;
        if (pts.length < 2) continue;

        const closed = part.closed !== false;
        const steps = Math.max(1, edgeSteps);

        context.beginPath();
        let started = false;

        const edgeCount = closed ? pts.length : pts.length - 1;
        for (let i = 0; i < edgeCount; i++) {
            const p1 = pts[i];
            const p2 = pts[(i + 1) % pts.length];

            for (let s = 0; s <= steps; s++) {
                // Skip the first sample of each edge except the very first edge to avoid duplicate vertices.
                if (i > 0 && s === 0) continue;

                // For open polylines, the final endpoint is handled after the loop.
                if (!closed && i === edgeCount - 1 && s === steps) continue;

                const t = s / steps;
                const x = p1[0] + (p2[0] - p1[0]) * t;
                const y = p1[1] + (p2[1] - p1[1]) * t;
                const mapped = mapPoint(x, y);
                if (!started) {
                    context.moveTo(mapped[0], mapped[1]);
                    started = true;
                } else {
                    context.lineTo(mapped[0], mapped[1]);
                }
            }
        }

        if (!closed) {
            const end = mapPoint(pts[pts.length - 1][0], pts[pts.length - 1][1]);
            if (!started) context.moveTo(end[0], end[1]);
            else context.lineTo(end[0], end[1]);
        } else {
            context.closePath();
        }

        if (part.fill) {
            context.fillStyle = part.fill;
            context.fill();
        }

        if (part.stroke) {
            context.strokeStyle = part.stroke;
            context.lineWidth = part.lineWidth || 1;
            context.stroke();
        }
    }
}

/**
 * @param {string} styleText
 * @returns {{fill?:string, stroke?:string}}
 */
function parseStylePaint(styleText) {
    /** @type {{fill?:string, stroke?:string}} */
    const out = {};
    for (const part of styleText.split(";")) {
        const idx = part.indexOf(":");
        if (idx < 0) continue;
        const key = part.slice(0, idx).trim().toLowerCase();
        const val = part.slice(idx + 1).trim();
        if (!val) continue;
        if (key === "fill") out.fill = val;
        if (key === "stroke") out.stroke = val;
    }
    return out;
}

/**
 * @param {Document} xml
 * @returns {Map<string, {fill?:string, stroke?:string}>}
 */
function getClassPaintMap(xml) {
    const map = new Map();
    xml.querySelectorAll("style").forEach((node) => {
        const css = node.textContent || "";
        const rx = /\.([_a-zA-Z][_a-zA-Z0-9-]*)\s*\{([^}]*)\}/g;
        let m = rx.exec(css);
        while (m) {
            map.set(m[1], parseStylePaint(m[2] || ""));
            m = rx.exec(css);
        }
    });
    return map;
}

/**
 * @param {string | null | undefined} color
 * @returns {boolean}
 */
function isCageRed(color) {
    if (!color) return false;
    const c = color.replace(/\s+/g, "").toLowerCase();
    return c === "red" || c === "#ff0000" || c === "#f00" || c === "rgb(255,0,0)";
}

/**
 * @param {Element} el
 * @param {Map<string, {fill?:string, stroke?:string}>} classPaints
 * @returns {{fill?:string, stroke?:string}}
 */
function resolvePaint(el, classPaints) {
    /** @type {{fill?:string, stroke?:string}} */
    const paint = {};
    const classes = (el.getAttribute("class") || "").split(/\s+/).filter(Boolean);
    for (const cls of classes) {
        const p = classPaints.get(cls);
        if (!p) continue;
        if (p.fill !== undefined) paint.fill = p.fill;
        if (p.stroke !== undefined) paint.stroke = p.stroke;
    }

    const stylePaint = parseStylePaint(el.getAttribute("style") || "");
    if (stylePaint.fill !== undefined) paint.fill = stylePaint.fill;
    if (stylePaint.stroke !== undefined) paint.stroke = stylePaint.stroke;

    const fillAttr = el.getAttribute("fill");
    const strokeAttr = el.getAttribute("stroke");
    if (fillAttr !== null) paint.fill = fillAttr;
    if (strokeAttr !== null) paint.stroke = strokeAttr;

    return paint;
}

/**
 * @param {string} d
 * @param {number} stepPx
 * @returns {number[][]}
 */
function samplePathDataRaw(d, stepPx) {
    const NS = "http://www.w3.org/2000/svg";
    const svg = document.createElementNS(NS, "svg");
    const path = document.createElementNS(NS, "path");
    path.setAttribute("d", d);
    svg.appendChild(path);

    svg.style.position = "absolute";
    svg.style.width = "0";
    svg.style.height = "0";
    svg.style.opacity = "0";
    document.body.appendChild(svg);

    const total = path.getTotalLength();
    const count = Math.max(32, Math.ceil(total / stepPx));
    const pts = [];
    for (let i = 0; i < count; i++) {
        const t = i / count;
        const p = path.getPointAtLength(t * total);
        pts.push([p.x, p.y]);
    }

    svg.remove();
    return pts;
}

/**
 * Split SVG path data into contour subpaths whenever a new M/m command starts.
 *
 * @param {string} d
 * @returns {string[]}
 */
function splitPathDataByMoveCommands(d) {
    const chunks = [];
    let current = "";

    for (let i = 0; i < d.length; i++) {
        const ch = d[i];
        const isCmd = /[a-zA-Z]/.test(ch);
        if (isCmd && (ch === "M" || ch === "m")) {
            if (current.trim()) chunks.push(current.trim());
            current = ch;
        } else {
            current += ch;
        }
    }

    if (current.trim()) chunks.push(current.trim());
    return chunks;
}

/**
 * @param {CharacterPart[]} parts
 * @param {number} targetMaxDim
 * @returns {CharacterPart[]}
 */
function normalizeCharacterParts(parts, targetMaxDim) {
    const all = parts.flatMap((p) => p.points);
    if (!all.length) return parts;

    const xs = all.map((p) => p[0]);
    const ys = all.map((p) => p[1]);
    const minX = Math.min(...xs);
    const maxX = Math.max(...xs);
    const minY = Math.min(...ys);
    const maxY = Math.max(...ys);
    const cx = (minX + maxX) * 0.5;
    const cy = (minY + maxY) * 0.5;
    const dim = Math.max(maxX - minX, maxY - minY, 1);
    const scale = targetMaxDim / dim;

    return parts.map((part) => ({
        ...part,
        points: part.points.map((p) => [(p[0] - cx) * scale, (p[1] - cy) * scale])
    }));
}

/**
 * @param {string[]} candidateUrls
 * @returns {Promise<string | null>}
 */
async function fetchFirstSvgText(candidateUrls) {
    for (const url of candidateUrls) {
        try {
            const response = await fetch(url, { cache: "no-store" });
            if (!response.ok) continue;
            const text = await response.text();
            if (text.includes("<svg")) return text;
        } catch {
            // Try next candidate URL.
        }
    }
    return null;
}

/**
 * @returns {Promise<CharacterPart[] | null>}
 */
async function loadGingerbreadCharacterParts() {
    const candidateUrls = [
        "./gingerbreadman-caged.svg",
        "/_common/clipart/gingerbreadman-caged.svg",
        "../../../../_common/clipart/gingerbreadman-caged.svg",
        "../../../_common/clipart/gingerbreadman-caged.svg",
        "../../_common/clipart/gingerbreadman-caged.svg",
        "../_common/clipart/gingerbreadman-caged.svg"
    ];

    const svgText = await fetchFirstSvgText(candidateUrls);
    if (!svgText) return null;

    const parser = new DOMParser();
    const xml = parser.parseFromString(svgText, "image/svg+xml");
    const classPaints = getClassPaintMap(xml);

    /** @type {CharacterPart[]} */
    const parts = [];
    xml.querySelectorAll("path").forEach((el) => {
        const d = el.getAttribute("d");
        if (!d) return;

        const paint = resolvePaint(el, classPaints);
        if (isCageRed(paint.fill) || isCageRed(paint.stroke)) return;

            const subpaths = splitPathDataByMoveCommands(d);
            subpaths.forEach((subD) => {
                const points = samplePathDataRaw(subD, 10);
                if (points.length < 3) return;

                parts.push({
                    points,
                    fill: paint.fill && paint.fill !== "none" ? paint.fill : undefined,
                    stroke: paint.stroke && paint.stroke !== "none" ? paint.stroke : undefined,
                    closed: true
                });
        });
    });

    if (!parts.length) return null;
    return normalizeCharacterParts(parts, 320);
}

/**
 * Draw a coordinate system grid on a canvas using a 3x3 matrix (row-major).
 *
 * @param {HTMLCanvasElement} canvas
 * @param {number[]} matrix
 * @param {{gridColor?: string, axisColor?: string, drawShapes?: boolean, clear?: boolean, limitGrid?: boolean}} [options]
 */
export function drawGrid(canvas, matrix, options = {}) {
    const gridColor = options.gridColor || "gray";
    const axisColor = options.axisColor || "black";
    const drawShapes = options.drawShapes !== false;
    const shouldClear = options.clear !== false;
    const limitGrid = options.limitGrid || false;

    if (!matrix) matrix = [1, 0, 0, 0, 1, 0, 0, 0, 1];
    const contextMaybe = canvas.getContext("2d");
    if (!contextMaybe) return;
    const context = contextMaybe;

    if (shouldClear) context.clearRect(0, 0, canvas.width, canvas.height);

    context.save();

    let minX = -200;
    let maxX = 200;
    let minY = -200;
    let maxY = 200;
    const spacing = 40;

    if (limitGrid) {
        minX = -120;
        maxX = 120;
        minY = -120;
        maxY = 120;
    } else if (matrix) {
        try {
            const m = matrix;
            const det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);

            if (Math.abs(det) > 1e-6) {
                const invDet = 1 / det;
                const inv = [
                    (m[4] * m[8] - m[5] * m[7]) * invDet,
                    (m[2] * m[7] - m[1] * m[8]) * invDet,
                    (m[1] * m[5] - m[2] * m[4]) * invDet,
                    (m[5] * m[6] - m[3] * m[8]) * invDet,
                    (m[0] * m[8] - m[2] * m[6]) * invDet,
                    (m[2] * m[3] - m[0] * m[5]) * invDet,
                    (m[3] * m[7] - m[4] * m[6]) * invDet,
                    (m[1] * m[6] - m[0] * m[7]) * invDet,
                    (m[0] * m[4] - m[1] * m[3]) * invDet
                ];

                const corners = [
                    [-canvas.width / 2, -canvas.height / 2],
                    [canvas.width / 2, -canvas.height / 2],
                    [canvas.width / 2, canvas.height / 2],
                    [-canvas.width / 2, canvas.height / 2]
                ];

                let minU = Infinity;
                let maxU = -Infinity;
                let minV = Infinity;
                let maxV = -Infinity;
                let allValid = true;

                corners.forEach((p) => {
                    const x = p[0];
                    const y = p[1];
                    const uRaw = inv[0] * x + inv[1] * y + inv[2];
                    const vRaw = inv[3] * x + inv[4] * y + inv[5];
                    const wRaw = inv[6] * x + inv[7] * y + inv[8];

                    if (Math.abs(wRaw) < 1e-5) {
                        allValid = false;
                    } else {
                        const u = uRaw / wRaw;
                        const v = vRaw / wRaw;
                        if (u < minU) minU = u;
                        if (u > maxU) maxU = u;
                        if (v < minV) minV = v;
                        if (v > maxV) maxV = v;
                    }
                });

                if (allValid && minU !== Infinity) {
                    const pad = 20;
                    const limit = 2000;

                    /** @param {number} currMin @param {number} currMax @param {number} newMin @param {number} newMax */
                    const expand = (currMin, currMax, newMin, newMax) => {
                        let nMin = Math.floor(newMin / spacing) * spacing - pad;
                        let nMax = Math.ceil(newMax / spacing) * spacing + pad;
                        nMin = Math.max(nMin, -limit);
                        nMax = Math.min(nMax, limit);
                        return [Math.min(currMin, nMin), Math.max(currMax, nMax)];
                    };

                    [minX, maxX] = expand(minX, maxX, minU, maxU);
                    [minY, maxY] = expand(minY, maxY, minV, maxV);
                }
            }
        } catch (e) {
            console.error(e);
        }
    }

    /** @param {number} u @param {number} v */
    function transform(u, v) {
        const m = matrix;
        const xTrans = m[0] * u + m[1] * v + m[2];
        const yTrans = m[3] * u + m[4] * v + m[5];
        const wTrans = m[6] * u + m[7] * v + m[8];
        const w = Math.abs(wTrans) < 0.00001 ? 0.00001 : wTrans;
        return [xTrans / w + canvas.width / 2, yTrans / w + canvas.height / 2];
    }

    /** @param {number} u @param {number} v */
    function getW(u, v) {
        const m = matrix;
        return m[6] * u + m[7] * v + m[8];
    }

    /** @param {number} u1 @param {number} v1 @param {number} u2 @param {number} v2 */
    function drawSafeLine(u1, v1, u2, v2) {
        const subdiv = 20;
        const dist = Math.hypot(u2 - u1, v2 - v1);
        const steps = Math.ceil(dist / subdiv);

        let started = false;
        /** @param {number} t */
        const getPt = (t) => {
            const u = u1 + (u2 - u1) * t;
            const v = v1 + (v2 - v1) * t;
            return { u, v, w: getW(u, v) };
        };

        let lastPt = getPt(0);

        if (Math.abs(lastPt.w) > 0.0001) {
            const p = transform(lastPt.u, lastPt.v);
            context.moveTo(p[0], p[1]);
            started = true;
        }

        for (let i = 1; i <= steps; i++) {
            const t = i / steps;
            const pt = getPt(t);

            if (lastPt.w * pt.w <= 0) {
                const p = transform(pt.u, pt.v);
                context.moveTo(p[0], p[1]);
                started = true;
            } else {
                const p = transform(pt.u, pt.v);
                if (!started) {
                    context.moveTo(p[0], p[1]);
                    started = true;
                } else {
                    context.lineTo(p[0], p[1]);
                }
            }
            lastPt = pt;
        }
    }

    context.lineWidth = 1;
    context.strokeStyle = gridColor;
    context.beginPath();

    const startU = Math.ceil(minX / spacing) * spacing;
    for (let u = startU; u <= maxX; u += spacing) {
        if (Math.abs(u) < 0.001) continue;
        drawSafeLine(u, minY, u, maxY);
    }

    const startV = Math.ceil(minY / spacing) * spacing;
    for (let v = startV; v <= maxY; v += spacing) {
        if (Math.abs(v) < 0.001) continue;
        drawSafeLine(minX, v, maxX, v);
    }
    context.stroke();

    context.lineWidth = 2;
    context.strokeStyle = axisColor;
    context.beginPath();
    drawSafeLine(minX, 0, maxX, 0);
    drawSafeLine(0, minY, 0, maxY);
    context.stroke();

    if (drawShapes) drawCharacter(context, transform, 1);

    context.restore();
}

/**
 * @param {HTMLCanvasElement} canvas
 * @param {Array<{x:number, y:number}>} points
 * @param {(points:Array<{x:number, y:number}>) => void} renderCallback
 * @param {(context:CanvasRenderingContext2D, points:Array<{x:number, y:number}>) => void} [controlOverlay]
 */
export function setupDraggablePoints(canvas, points, renderCallback, controlOverlay) {
    const contextMaybe = canvas.getContext("2d");
    if (!contextMaybe) return () => {};
    const context = contextMaybe;

    /** @type {number | null} */
    let draggingPoint = null;

    function draw() {
        renderCallback(points);

        const cx = canvas.width / 2;
        const cy = canvas.height / 2;

        context.save();
        context.translate(cx, cy);

        if (controlOverlay) {
            controlOverlay(context, points);
        }

        points.forEach((p) => {
            context.beginPath();
            context.arc(p.x, p.y, 8, 0, Math.PI * 2);
            context.fillStyle = "black";
            context.fill();
            context.strokeStyle = "white";
            context.lineWidth = 2;
            context.stroke();
        });
        context.restore();
    }

    /** @param {MouseEvent} e */
    function toLocal(e) {
        const rect = canvas.getBoundingClientRect();
        const sx = canvas.width / rect.width;
        const sy = canvas.height / rect.height;
        const x = (e.clientX - rect.left) * sx;
        const y = (e.clientY - rect.top) * sy;
        return [x - canvas.width / 2, y - canvas.height / 2];
    }

    canvas.addEventListener("mousedown", (e) => {
        const [mx, my] = toLocal(e);

        for (let i = points.length - 1; i >= 0; i--) {
            const d = (mx - points[i].x) ** 2 + (my - points[i].y) ** 2;
            if (d < 100) {
                draggingPoint = i;
                e.preventDefault();
                break;
            }
        }
    });

    window.addEventListener("mousemove", (e) => {
        if (draggingPoint !== null) {
            const [mx, my] = toLocal(e);

            points[draggingPoint].x = mx;
            points[draggingPoint].y = my;
            draw();
        }
    });

    window.addEventListener("mouseup", () => {
        draggingPoint = null;
    });

    draw();
    return draw;
}

/**
 * Draw a coordinate grid by sampling a general mapping function.
 * @param {HTMLCanvasElement} canvas
 * @param {(x:number, y:number) => number[]} func
 */
export function drawGridFunction(canvas, func) {
    const contextMaybe = canvas.getContext("2d");
    if (!contextMaybe) return;
    const context = contextMaybe;

    context.clearRect(0, 0, canvas.width, canvas.height);
    context.save();

    const w = canvas.width;
    const h = canvas.height;
    const cx = w / 2;
    const cy = h / 2;

    /** @param {number} u @param {number} v */
    function transform(u, v) {
        const p = func(u, v);
        return [p[0] + cx, p[1] + cy];
    }

    /** @param {number[]} p */
    function isInside(p) {
        return p[0] >= 0 && p[0] <= w && p[1] >= 0 && p[1] <= h;
    }

    const spacing = 40;
    const rangeX = w / 2 + spacing;
    const rangeY = h / 2 + spacing;

    /** @param {number} u1 @param {number} v1 @param {number} u2 @param {number} v2 */
    function drawCurvedLine(u1, v1, u2, v2) {
        const pStart = transform(u1, v1);
        const pEnd = transform(u2, v2);

        if (!isInside(pStart) && !isInside(pEnd)) return;

        const steps = 4;
        context.beginPath();
        context.moveTo(pStart[0], pStart[1]);

        for (let i = 1; i <= steps; i++) {
            const t = i / steps;
            const u = u1 + (u2 - u1) * t;
            const v = v1 + (v2 - v1) * t;
            const p = transform(u, v);
            context.lineTo(p[0], p[1]);
        }
        context.stroke();
    }

    const startU = Math.ceil(-rangeX / spacing) * spacing;
    const endU = Math.floor(rangeX / spacing) * spacing;

    context.lineWidth = 1;
    context.strokeStyle = "gray";

    for (let u = startU; u <= endU; u += spacing) {
        if (Math.abs(u) < 0.001) continue;
        for (let v = -rangeY; v < rangeY; v += spacing) {
            drawCurvedLine(u, v, u, v + spacing);
        }
    }

    const startV = Math.ceil(-rangeY / spacing) * spacing;
    const endV = Math.floor(rangeY / spacing) * spacing;

    for (let v = startV; v <= endV; v += spacing) {
        if (Math.abs(v) < 0.001) continue;
        for (let u = -rangeX; u < rangeX; u += spacing) {
            drawCurvedLine(u, v, u + spacing, v);
        }
    }

    context.lineWidth = 2;
    context.strokeStyle = "black";
    for (let v = -rangeY; v < rangeY; v += spacing) {
        drawCurvedLine(0, v, 0, v + spacing);
    }
    for (let u = -rangeX; u < rangeX; u += spacing) {
        drawCurvedLine(u, 0, u + spacing, 0);
    }

    drawCharacter(context, transform, 4);

    context.restore();
}

/**
 * Create a demo card containing heading, description, and one interactive canvas.
 *
 * @param {HTMLElement | null} container
 * @param {string} title
 * @param {string} description
 * @param {Array<{x:number, y:number}>} initialPoints
 * @param {(canvas:HTMLCanvasElement, points:Array<{x:number, y:number}>) => void} renderCallback
 * @param {(context:CanvasRenderingContext2D, points:Array<{x:number, y:number}>) => void} [controlOverlay]
 */
export function createDemoBox(container, title, description, initialPoints, renderCallback, controlOverlay) {
    if (!container) return () => {};

    container.classList.add("trdemo-box");

    const h2 = document.createElement("h2");
    h2.textContent = title;
    container.appendChild(h2);

    const p = document.createElement("p");
    p.textContent = description;
    container.appendChild(p);

    const canvas = document.createElement("canvas");
    canvas.width = 400;
    canvas.height = 400;

    const wrapper = document.createElement("div");
    wrapper.style.position = "relative";
    wrapper.style.display = "inline-block";
    wrapper.style.textAlign = "right";

    wrapper.appendChild(canvas);
    container.appendChild(wrapper);

    const savedPoints = initialPoints.map((pt) => ({ ...pt }));

    const draw = setupDraggablePoints(
        canvas,
        initialPoints,
        (points) => {
            renderCallback(canvas, points);
        },
        controlOverlay
    );

    const btn = document.createElement("button");
    btn.type = "button";
    btn.textContent = "Reset";
    btn.style.display = "inline-block";
    btn.style.marginTop = "8px";
    btn.onclick = () => {
        for (let i = 0; i < initialPoints.length; i++) {
            initialPoints[i].x = savedPoints[i].x;
            initialPoints[i].y = savedPoints[i].y;
        }
        draw();
    };
    wrapper.appendChild(btn);

    return draw;
}

/**
 * Solve linear system A * x = B with Gaussian elimination.
 * @param {number[][]} A
 * @param {number[]} B
 * @returns {number[] | null}
 */
function solveLinearSystem(A, B) {
    const n = A.length;
    const M = A.map((row) => [...row]);
    const x = [...B];

    for (let i = 0; i < n; i++) {
        let pivotRow = i;
        for (let j = i + 1; j < n; j++) {
            if (Math.abs(M[j][i]) > Math.abs(M[pivotRow][i])) pivotRow = j;
        }

        [M[i], M[pivotRow]] = [M[pivotRow], M[i]];
        [x[i], x[pivotRow]] = [x[pivotRow], x[i]];

        const pivot = M[i][i];
        if (Math.abs(pivot) < 1e-10) return null;

        for (let j = i + 1; j < n; j++) {
            const factor = M[j][i] / pivot;
            x[j] -= factor * x[i];
            for (let k = i; k < n; k++) {
                M[j][k] -= factor * M[i][k];
            }
        }
    }

    const result = new Array(n).fill(0);
    for (let i = n - 1; i >= 0; i--) {
        let sum = 0;
        for (let j = i + 1; j < n; j++) {
            sum += M[i][j] * result[j];
        }
        result[i] = (x[i] - sum) / M[i][i];
    }
    return result;
}

/**
 * @param {number[]} src
 * @param {number[]} dst
 * @returns {number[] | null}
 */
function getAffineMatrix(src, dst) {
    const A = [
        [src[0], src[1], 1],
        [src[2], src[3], 1],
        [src[4], src[5], 1]
    ];

    const BU = [dst[0], dst[2], dst[4]];
    const BV = [dst[1], dst[3], dst[5]];

    const row1 = solveLinearSystem(A, BU);
    const row2 = solveLinearSystem(A, BV);

    if (!row1 || !row2) return null;

    return [...row1, ...row2, 0, 0, 1];
}

/**
 * @param {number[]} src
 * @param {number[]} dst
 * @returns {(x:number, y:number) => number[]}
 */
function getBilinearFunction(src, dst) {
    let minX = Infinity;
    let maxX = -Infinity;
    let minY = Infinity;
    let maxY = -Infinity;
    for (let i = 0; i < 4; i++) {
        minX = Math.min(minX, src[i * 2]);
        maxX = Math.max(maxX, src[i * 2]);
        minY = Math.min(minY, src[i * 2 + 1]);
        maxY = Math.max(maxY, src[i * 2 + 1]);
    }

    return function bilinearMap(x, y) {
        const u = (x - minX) / (maxX - minX);
        const v = (y - minY) / (maxY - minY);

        const P0x = dst[0];
        const P0y = dst[1];
        const P1x = dst[2];
        const P1y = dst[3];
        const P2x = dst[4];
        const P2y = dst[5];
        const P3x = dst[6];
        const P3y = dst[7];

        const resX = (1 - u) * (1 - v) * P0x + u * (1 - v) * P1x + u * v * P2x + (1 - u) * v * P3x;
        const resY = (1 - u) * (1 - v) * P0y + u * (1 - v) * P1y + u * v * P2y + (1 - u) * v * P3y;

        return [resX, resY];
    };
}

/**
 * @param {number} size
 * @param {number} n
 * @returns {Array<{x:number, y:number}>}
 */
function getGridPoints(size, n) {
    const points = [];
    const count = n + 2;
    const step = size / (n + 1);
    const start = -size / 2;

    for (let r = 0; r < count; r++) {
        for (let c = 0; c < count; c++) {
            points.push({
                x: start + c * step,
                y: start + r * step
            });
        }
    }

    return points;
}

/**
 * @param {number} size
 * @param {number} n
 * @param {Array<{x:number, y:number}>} dstPoints
 * @param {boolean} [usePhantomPoints=true]
 * @returns {(x:number, y:number) => number[]}
 */
function getPiecewiseBicubic(size, n, dstPoints, usePhantomPoints = true) {
    const count = n + 2;
    const step = size / (n + 1);
    const start = -size / 2;

    return function bicubicMap(x, y) {
        const uGlobal = (x - start) / step;
        const vGlobal = (y - start) / step;

        let c = Math.floor(uGlobal);
        let r = Math.floor(vGlobal);

        if (!usePhantomPoints) {
            c = Math.max(0, Math.min(c, n));
            r = Math.max(0, Math.min(r, n));
        }

        const u = uGlobal - c;
        const v = vGlobal - r;

        /** @param {number} col @param {number} row */
        function getPoint(col, row) {
            if (col >= 0 && col < count && row >= 0 && row < count) {
                return dstPoints[row * count + col];
            }

            const validC = Math.max(0, Math.min(col, count - 1));
            const validR = Math.max(0, Math.min(row, count - 1));
            const p = dstPoints[validR * count + validC];
            return {
                x: p.x + (col - validC) * step,
                y: p.y + (row - validR) * step
            };
        }

        const P00 = getPoint(c, r);
        const P10 = getPoint(c + 1, r);
        const P11 = getPoint(c + 1, r + 1);
        const P01 = getPoint(c, r + 1);

        const u2 = u * u;
        const u3 = u2 * u;
        const v2 = v * v;
        const v3 = v2 * v;

        const h0u = 2 * u3 - 3 * u2 + 1;
        const h1u = -2 * u3 + 3 * u2;
        const h2u = u3 - 2 * u2 + u;
        const h3u = u3 - u2;

        const h0v = 2 * v3 - 3 * v2 + 1;
        const h1v = -2 * v3 + 3 * v2;
        const h2v = v3 - 2 * v2 + v;
        const h3v = v3 - v2;

        let posX = (h0u * h0v) * P00.x + (h1u * h0v) * P10.x + (h0u * h1v) * P01.x + (h1u * h1v) * P11.x;
        let posY = (h0u * h0v) * P00.y + (h1u * h0v) * P10.y + (h0u * h1v) * P01.y + (h1u * h1v) * P11.y;

        const weightTu = h2u + h3u;
        posX += weightTu * step;

        const weightTv = h2v + h3v;
        posY += weightTv * step;

        return [posX, posY];
    };
}

/**
 * Standard uniform cubic B-spline FFD over a regular control grid.
 *
 * @param {number} size
 * @param {number} n
 * @param {Array<{x:number, y:number}>} dstPoints
 * @param {boolean} [usePhantomPoints=true]
 * @returns {(x:number, y:number) => number[]}
 */
function getPiecewiseBSpline(size, n, dstPoints, usePhantomPoints = true) {
    const count = n + 2;
    const step = size / (n + 1);
    const start = -size / 2;

    return function bsplineMap(x, y) {
        const uGlobal = (x - start) / step;
        const vGlobal = (y - start) / step;

        // B-spline needs 4 control points per axis for each sample.
        let c = Math.floor(uGlobal) - 1;
        let r = Math.floor(vGlobal) - 1;

        if (!usePhantomPoints) {
            c = Math.max(0, Math.min(c, n - 1));
            r = Math.max(0, Math.min(r, n - 1));
        }

        const u = uGlobal - (c + 1);
        const v = vGlobal - (r + 1);

        /** @param {number} col @param {number} row */
        function getPoint(col, row) {
            if (col >= 0 && col < count && row >= 0 && row < count) {
                return dstPoints[row * count + col];
            }

            const validC = Math.max(0, Math.min(col, count - 1));
            const validR = Math.max(0, Math.min(row, count - 1));
            const p = dstPoints[validR * count + validC];
            return {
                x: p.x + (col - validC) * step,
                y: p.y + (row - validR) * step
            };
        }

        // Uniform cubic B-spline basis functions.
        const u2 = u * u;
        const u3 = u2 * u;
        const v2 = v * v;
        const v3 = v2 * v;

        const bu = [
            ((1 - u) * (1 - u) * (1 - u)) / 6,
            (3 * u3 - 6 * u2 + 4) / 6,
            (-3 * u3 + 3 * u2 + 3 * u + 1) / 6,
            u3 / 6
        ];

        const bv = [
            ((1 - v) * (1 - v) * (1 - v)) / 6,
            (3 * v3 - 6 * v2 + 4) / 6,
            (-3 * v3 + 3 * v2 + 3 * v + 1) / 6,
            v3 / 6
        ];

        let posX = 0;
        let posY = 0;
        for (let j = 0; j < 4; j++) {
            for (let i = 0; i < 4; i++) {
                const p = getPoint(c + i, r + j);
                const w = bu[i] * bv[j];
                posX += w * p.x;
                posY += w * p.y;
            }
        }

        return [posX, posY];
    };
}

/** @param {string} id */
export function demoAffine(id) {
    return createDemoBox(
        document.getElementById(id),
        "Interactive Affine",
        "Drag three points to apply an affine transform to the coordinate system.",
        [
            { x: -160, y: 160 },
            { x: -160, y: -160 },
            { x: 160, y: -160 }
        ],
        (canvas, points) => {
            const src = [-160, 160, -160, -160, 160, -160];
            /** @type {number[]} */
            const dst = [];
            points.forEach((p) => dst.push(p.x, p.y));

            const matrix = getAffineMatrix(src, dst);
            if (matrix) drawGrid(canvas, matrix);
        },
        (context, points) => {
            // For affine with 3 handles, draw the implied 4th corner to show the full quad.
            const p0 = points[0];
            const p1 = points[1];
            const p2 = points[2];
            const p3 = {
                x: p0.x + p2.x - p1.x,
                y: p0.y + p2.y - p1.y
            };

            context.beginPath();
            context.moveTo(p0.x, p0.y);
            context.lineTo(p1.x, p1.y);
            context.lineTo(p2.x, p2.y);
            context.lineTo(p3.x, p3.y);
            context.closePath();
            context.strokeStyle = "#0b4fb3";
            context.lineWidth = 2;
            context.stroke();
        }
    );
}

/** @param {string} id */
export function demoBilinear(id) {
    return createDemoBox(
        document.getElementById(id),
        "Interactive Bilinear Interpolation",
        "Drag four corner points to define a bilinear warp.",
        [
            { x: -160, y: -160 },
            { x: 160, y: -160 },
            { x: 160, y: 160 },
            { x: -160, y: 160 }
        ],
        (canvas, points) => {
            const src = [-160, -160, 160, -160, 160, 160, -160, 160];
            /** @type {number[]} */
            const dst = [];
            points.forEach((p) => dst.push(p.x, p.y));

            const func = getBilinearFunction(src, dst);
            if (func) drawGridFunction(canvas, func);
        },
        (context, points) => {
            context.beginPath();
            context.moveTo(points[0].x, points[0].y);
            for (let i = 1; i < points.length; i++) {
                context.lineTo(points[i].x, points[i].y);
            }
            context.closePath();
            context.strokeStyle = "#0b4fb3";
            context.lineWidth = 2;
            context.stroke();
        }
    );
}

/** @param {string} id */
export function demoWarpBicubic5(id) {
    const gridSize = 300;
    const gridN = 3;
    const container = document.getElementById(id);
    if (!container) return;

    const pGridBicubic = getGridPoints(gridSize, gridN);

    const label = document.createElement("label");
    const checkbox = document.createElement("input");
    checkbox.type = "checkbox";
    checkbox.checked = true;
    label.style.display = "block";
    label.style.marginTop = "10px";
    label.appendChild(checkbox);
    label.appendChild(document.createTextNode(" Use phantom points"));

    const draw = createDemoBox(
        container,
        "Interactive Grid Warp (Bicubic 5x5)",
        "5x5 control grid with piecewise bicubic Hermite interpolation.",
        pGridBicubic,
        (canvas, points) => {
            const usePhantom = checkbox.checked;
            const func = getPiecewiseBicubic(gridSize, gridN, points, usePhantom);
            if (func) drawGridFunction(canvas, func);
        }
    );

    container.appendChild(label);
    checkbox.onclick = draw;

    return draw;
}

/** @param {string} id */
export function demoWarpBSpline5(id) {
    const gridSize = 300;
    const gridN = 3;
    const displacementGain = 1.5;
    const container = document.getElementById(id);
    if (!container) return;

    const pGridBSpline = getGridPoints(gridSize, gridN);
    const pGridBSplineRest = pGridBSpline.map((p) => ({ x: p.x, y: p.y }));

    const label = document.createElement("label");
    const checkbox = document.createElement("input");
    checkbox.type = "checkbox";
    checkbox.checked = true;
    label.style.display = "block";
    label.style.marginTop = "10px";
    label.appendChild(checkbox);
    label.appendChild(document.createTextNode(" Use phantom points"));

    const draw = createDemoBox(
        container,
        "Interactive Grid Warp (B-spline FFD 5x5)",
        "5x5 control grid with a standard uniform cubic B-spline FFD.",
        pGridBSpline,
        (canvas, points) => {
            const usePhantom = checkbox.checked;
            const gainedPoints = points.map((p, i) => {
                const rest = pGridBSplineRest[i];
                return {
                    x: rest.x + (p.x - rest.x) * displacementGain,
                    y: rest.y + (p.y - rest.y) * displacementGain
                };
            });

            const func = getPiecewiseBSpline(gridSize, gridN, gainedPoints, usePhantom);
            if (func) drawGridFunction(canvas, func);
        }
    );

    container.appendChild(label);
    checkbox.onclick = draw;

    return draw;
}

export function initTransformDeformDemos() {
    const redrawCandidates = [
        demoAffine("demo-affine"),
        demoBilinear("demo-bilinear"),
        demoWarpBicubic5("demo-warp-bicubic-5x5"),
        demoWarpBSpline5("demo-warp-bspline-5x5")
    ];

    /** @type {Array<() => void>} */
    const redraws = redrawCandidates.filter((draw) => typeof draw === "function");

    const characterSelect = document.getElementById("trdemo-character-select");
    if (!(characterSelect instanceof HTMLSelectElement)) return;

    const redrawAll = () => {
        redraws.forEach((draw) => draw());
    };

    characterSelect.onchange = async () => {
        if (characterSelect.value === "gingerbreadman") {
            if (!GINGERBREAD_CHARACTER_PARTS) {
                const loaded = await loadGingerbreadCharacterParts();
                if (!loaded) {
                    characterSelect.value = "octopus";
                    CURRENT_CHARACTER_PARTS = SIMPLE_CHARACTER_PARTS;
                    redrawAll();
                    return;
                }
                GINGERBREAD_CHARACTER_PARTS = loaded;
            }
            CURRENT_CHARACTER_PARTS = GINGERBREAD_CHARACTER_PARTS;
        } else {
            CURRENT_CHARACTER_PARTS = SIMPLE_CHARACTER_PARTS;
        }
        redrawAll();
    };
}
