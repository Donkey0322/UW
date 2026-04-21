// @ts-check
/*
 * Cage-based deformation demo (Mean Value Coordinates).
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

const SIMPLE_OCTOPUS_VIEWBOX_CENTER_X = 973;
const SIMPLE_OCTOPUS_VIEWBOX_CENTER_Y = 852.60705;
const SIMPLE_OCTOPUS_LOCAL_SCALE = 0.15;

const GINGERBREAD_VIEWBOX_CENTER_X = 756.05;
const GINGERBREAD_VIEWBOX_CENTER_Y = 902.5;
const GINGERBREAD_LOCAL_SCALE = 0.15;

/** @type {CharacterPart[] | null} */
let GINGERBREAD_REST_PARTS = null;

/** @type {CageCandidate[] | null} */
let GINGERBREAD_CAGE_CANDIDATES = null;

/**
 * Sample an SVG path into local points.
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

    svg.style.position = "absolute";
    svg.style.width = "0";
    svg.style.height = "0";
    svg.style.opacity = "0";
    document.body.appendChild(svg);

    const total = path.getTotalLength();
    const count = Math.max(60, Math.ceil(total / stepPx));

    const cx = SIMPLE_OCTOPUS_VIEWBOX_CENTER_X;
    const cy = SIMPLE_OCTOPUS_VIEWBOX_CENTER_Y;
    const scale = SIMPLE_OCTOPUS_LOCAL_SCALE;

    const pts = [];
    for (let i = 0; i < count; i++) {
        const t = i / count;
        const p = path.getPointAtLength(t * total);
        pts.push([(p.x - cx) * scale, (p.y - cy) * scale]);
    }

    svg.remove();
    return pts;
}

/**
 * @param {number} x
 * @param {number} y
 * @returns {number[]}
 */
function toLocalOctopusCoords(x, y) {
    return [
        (x - SIMPLE_OCTOPUS_VIEWBOX_CENTER_X) * SIMPLE_OCTOPUS_LOCAL_SCALE,
        (y - SIMPLE_OCTOPUS_VIEWBOX_CENTER_Y) * SIMPLE_OCTOPUS_LOCAL_SCALE
    ];
}

/**
 * @param {number} x
 * @param {number} y
 * @returns {number[]}
 */
function toLocalGingerCoords(x, y) {
    return [
        (x - GINGERBREAD_VIEWBOX_CENTER_X) * GINGERBREAD_LOCAL_SCALE,
        (y - GINGERBREAD_VIEWBOX_CENTER_Y) * GINGERBREAD_LOCAL_SCALE
    ];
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
            // Try the next candidate URL.
        }
    }
    return null;
}

/**
 * @param {number[][]} points
 * @returns {number[][]}
 */
function normalizeCagePoints(points) {
    const out = [];
    const eps2 = 1e-8;

    for (const p of points) {
        if (!out.length) {
            out.push(p);
            continue;
        }
        const q = out[out.length - 1];
        const d2 = (p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2;
        if (d2 > eps2) out.push(p);
    }

    if (out.length >= 2) {
        const first = out[0];
        const last = out[out.length - 1];
        const d2 = (first[0] - last[0]) ** 2 + (first[1] - last[1]) ** 2;
        if (d2 <= eps2) out.pop();
    }

    return out;
}

/**
 * @param {number[][]} poly
 * @returns {number}
 */
function polygonSignedArea(poly) {
    if (poly.length < 3) return 0;
    let a = 0;
    for (let i = 0; i < poly.length; i++) {
        const j = (i + 1) % poly.length;
        a += poly[i][0] * poly[j][1] - poly[j][0] * poly[i][1];
    }
    return 0.5 * a;
}

/**
 * @param {number[]} p
 * @param {number[][]} poly
 * @returns {boolean}
 */
function pointInPolygon(p, poly) {
    let inside = false;
    const x = p[0];
    const y = p[1];
    for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
        const xi = poly[i][0];
        const yi = poly[i][1];
        const xj = poly[j][0];
        const yj = poly[j][1];

        const intersects = yi > y !== yj > y && x < ((xj - xi) * (y - yi)) / (yj - yi + 1e-12) + xi;
        if (intersects) inside = !inside;
    }
    return inside;
}

/**
 * Pick a robust default cage: prefer cages that contain the octopus rest points,
 * then break ties by area.
 *
 * @param {CageCandidate[]} candidates
 * @param {number[][]} samplePoints
 * @returns {number}
 */
function chooseDefaultCageIndex(candidates, samplePoints) {
    if (!candidates.length) return 0;

    let best = 0;
    let bestScore = -Infinity;

    for (let i = 0; i < candidates.length; i++) {
        const pts = candidates[i].points;
        const areaAbs = Math.abs(polygonSignedArea(pts));
        if (!Number.isFinite(areaAbs) || areaAbs < 1) continue;

        let insideCount = 0;
        for (const p of samplePoints) {
            if (pointInPolygon(p, pts)) insideCount++;
        }
        const insideRatio = samplePoints.length ? insideCount / samplePoints.length : 0;

        const vertexPenalty = pts.length > 80 ? 0.6 : 1.0;
        const score = insideRatio * 1_000_000 + areaAbs * vertexPenalty;
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }

    return best;
}

/**
 * @param {string} pointsAttr
 * @returns {number[][]}
 */
function parsePointsAttribute(pointsAttr) {
    const nums = pointsAttr.match(/[-+]?\d*\.?\d+(?:e[-+]?\d+)?/gi) || [];
    const pts = [];
    for (let i = 0; i + 1 < nums.length; i += 2) {
        const x = Number(nums[i]);
        const y = Number(nums[i + 1]);
        if (!Number.isFinite(x) || !Number.isFinite(y)) continue;
        pts.push([x, y]);
    }
    return pts;
}

/**
 * @param {string} d
 * @param {number} stepPx
 * @returns {number[][]}
 */
function samplePathData(d, stepPx) {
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
    const count = Math.max(6, Math.ceil(total / stepPx));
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
 * @param {number[][]} points
 * @returns {number[]}
 */
function bboxCenter(points) {
    if (!points.length) return [0, 0];
    let minX = points[0][0];
    let maxX = points[0][0];
    let minY = points[0][1];
    let maxY = points[0][1];

    for (let i = 1; i < points.length; i++) {
        const p = points[i];
        if (p[0] < minX) minX = p[0];
        if (p[0] > maxX) maxX = p[0];
        if (p[1] < minY) minY = p[1];
        if (p[1] > maxY) maxY = p[1];
    }

    return [(minX + maxX) * 0.5, (minY + maxY) * 0.5];
}

/**
 * @param {string | null} color
 * @returns {boolean}
 */
function isRedColor(color) {
    if (!color) return false;
    const c = color.replace(/\s+/g, "").toLowerCase();
    return c === "red" || c === "#ff0000" || c === "#f00" || c === "rgb(255,0,0)";
}

/**
 * @param {string} cssBlock
 * @returns {boolean}
 */
function cssBlockHasRedFillOrStroke(cssBlock) {
    return /(stroke|fill)\s*:\s*(#ff0000|#f00|red|rgb\(\s*255\s*,\s*0\s*,\s*0\s*\))/i.test(cssBlock);
}

/**
 * @param {Element} el
 * @returns {boolean}
 */
function hasRedStroke(el) {
    const stroke = el.getAttribute("stroke");
    if (isRedColor(stroke)) return true;

    const style = (el.getAttribute("style") || "").toLowerCase();
    return style.includes("stroke:#ff0000") || style.includes("stroke:#f00") || style.includes("stroke:red") || style.includes("stroke:rgb(255,0,0)");
}

/**
 * @param {Element} el
 * @returns {boolean}
 */
function hasRedFill(el) {
    const fill = el.getAttribute("fill");
    if (isRedColor(fill)) return true;

    const style = (el.getAttribute("style") || "").toLowerCase();
    return style.includes("fill:#ff0000") || style.includes("fill:#f00") || style.includes("fill:red") || style.includes("fill:rgb(255,0,0)");
}

/**
 * @param {Element} el
 * @returns {boolean}
 */
function isRedCageElement(el) {
    return hasRedStroke(el) || hasRedFill(el);
}

/**
 * Parse style-tag class rules and return class names that define a red fill/stroke.
 *
 * @param {Document} xml
 * @returns {Set<string>}
 */
function getRedClassesFromStyleTags(xml) {
    const redClasses = new Set();
    const styleNodes = xml.querySelectorAll("style");

    styleNodes.forEach((node) => {
        const css = node.textContent || "";
        const rx = /\.([_a-zA-Z][_a-zA-Z0-9-]*)\s*\{([^}]*)\}/g;
        let m = rx.exec(css);
        while (m) {
            const className = m[1];
            const body = m[2] || "";
            if (cssBlockHasRedFillOrStroke(body)) {
                redClasses.add(className);
            }
            m = rx.exec(css);
        }
    });

    return redClasses;
}

/**
 * @param {Element} el
 * @param {Set<string>} redClasses
 * @returns {boolean}
 */
function hasRedClass(el, redClasses) {
    const cls = el.getAttribute("class") || "";
    if (!cls) return false;
    const classes = cls.split(/\s+/).filter(Boolean);
    return classes.some((c) => redClasses.has(c));
}

/**
 * @typedef {{ points:number[][], label:string }} CageCandidate
 */

/**
 * Load cage geometry candidates from red polygon/polyline/path in simple-octopus.svg.
 *
 * @returns {Promise<CageCandidate[] | null>}
 */
async function loadCagesFromSimpleOctopusSVG() {
    try {
        // Support both repository-root serving and page-relative serving.
        const candidateUrls = [
            "./simple-octopus.svg",
        ];

        let svgText = null;
        for (const url of candidateUrls) {
            try {
                const response = await fetch(url, { cache: "no-store" });
                if (!response.ok) continue;
                svgText = await response.text();
                if (svgText && svgText.includes("<svg")) break;
            } catch {
                // Try the next candidate URL.
            }
        }

        if (!svgText) return null;

        const parser = new DOMParser();
        const xml = parser.parseFromString(svgText, "image/svg+xml");
        const redClasses = getRedClassesFromStyleTags(xml);

        // Align cages from the SVG's coordinate frame to the hard-coded octopus path frame.
        // This compensates for Illustrator exports that translate all geometry together.
        let alignDx = 0;
        let alignDy = 0;
        const svgMainPath = xml.querySelector("path.st1");
        const svgMainD = svgMainPath?.getAttribute("d") || "";
        if (svgMainD) {
            const refPts = samplePathData(SIMPLE_OCTOPUS_MAIN_PATH, 28);
            const svgPts = samplePathData(svgMainD, 28);
            if (refPts.length >= 6 && svgPts.length >= 6) {
                const refC = bboxCenter(refPts);
                const svgC = bboxCenter(svgPts);
                alignDx = refC[0] - svgC[0];
                alignDy = refC[1] - svgC[1];
            }
        }

        /** @type {CageCandidate[]} */
        const candidates = [];
        let candidateIndex = 0;

        xml.querySelectorAll("polygon, polyline, path").forEach((el) => {
            if (!(isRedCageElement(el) || hasRedClass(el, redClasses))) return;

            let pts = [];
            if (el.tagName.toLowerCase() === "polygon" || el.tagName.toLowerCase() === "polyline") {
                pts = parsePointsAttribute(el.getAttribute("points") || "");
            } else {
                const d = el.getAttribute("d");
                if (!d) return;
                pts = samplePathData(d, 40);
            }

            const normalized = normalizeCagePoints(pts);
            if (normalized.length < 3) return;

            candidateIndex++;
            const tag = el.tagName.toLowerCase();
            const cls = (el.getAttribute("class") || "").trim();
            const classSuffix = cls ? ` .${cls.split(/\s+/).join(".")}` : "";
            candidates.push({
                points: normalized.map((p) => toLocalOctopusCoords(p[0] + alignDx, p[1] + alignDy)),
                label: `${candidateIndex}. ${tag}${classSuffix} (${normalized.length} pts)`
            });
        });

        if (!candidates.length) return null;
        return candidates;
    } catch (err) {
        console.warn("Could not load cage geometry from simple-octopus.svg", err);
        return null;
    }
}

/**
 * @returns {Promise<CharacterPart[] | null>}
 */
async function loadGingerbreadRestParts() {
    if (GINGERBREAD_REST_PARTS) return GINGERBREAD_REST_PARTS;

    const candidateUrls = [
        "./gingerbreadman-caged.svg",
    ];

    try {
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
            if (isRedColor(paint.fill || null) || isRedColor(paint.stroke || null)) return;

            const subpaths = splitPathDataByMoveCommands(d);
            subpaths.forEach((subD) => {
                const points = samplePathData(subD, 10).map((p) => toLocalGingerCoords(p[0], p[1]));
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
        GINGERBREAD_REST_PARTS = parts;
        return parts;
    } catch (err) {
        console.warn("Could not load gingerbread character geometry", err);
        return null;
    }
}

/**
 * @returns {Promise<CageCandidate[] | null>}
 */
async function loadCagesFromGingerbreadSVG() {
    if (GINGERBREAD_CAGE_CANDIDATES) return GINGERBREAD_CAGE_CANDIDATES;

    const candidateUrls = [
        "./gingerbreadman-caged.svg"
    ];

    try {
        const svgText = await fetchFirstSvgText(candidateUrls);
        if (!svgText) return null;

        const parser = new DOMParser();
        const xml = parser.parseFromString(svgText, "image/svg+xml");
        const redClasses = getRedClassesFromStyleTags(xml);

        /** @type {CageCandidate[]} */
        const candidates = [];
        let candidateIndex = 0;

        xml.querySelectorAll("polygon, polyline, path").forEach((el) => {
            if (!(isRedCageElement(el) || hasRedClass(el, redClasses))) return;

            let pts = [];
            if (el.tagName.toLowerCase() === "polygon" || el.tagName.toLowerCase() === "polyline") {
                pts = parsePointsAttribute(el.getAttribute("points") || "");
            } else {
                const d = el.getAttribute("d");
                if (!d) return;
                pts = samplePathData(d, 36);
            }

            const normalized = normalizeCagePoints(pts);
            if (normalized.length < 3) return;

            candidateIndex++;
            const tag = el.tagName.toLowerCase();
            const cls = (el.getAttribute("class") || "").trim();
            const classSuffix = cls ? ` .${cls.split(/\s+/).join(".")}` : "";
            candidates.push({
                points: normalized.map((p) => toLocalGingerCoords(p[0], p[1])),
                label: `${candidateIndex}. ${tag}${classSuffix} (${normalized.length} pts)`
            });
        });

        if (!candidates.length) return null;
        GINGERBREAD_CAGE_CANDIDATES = candidates;
        return candidates;
    } catch (err) {
        console.warn("Could not load cage geometry from gingerbreadman-caged.svg", err);
        return null;
    }
}

/** @type {CharacterPart[]} */
const OCTOPUS_REST_PARTS = [
    {
        points: sampleSimpleOctopusPath(SIMPLE_OCTOPUS_MAIN_PATH, 18),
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

/**
 * @typedef {{
 *   parts: CharacterPart[],
 *   weights: number[][][]
 * }} WeightedCharacter
 */

/**
 * @param {number[]} p
 * @param {number[]} a
 * @param {number[]} b
 */
function pointOnSegment(p, a, b) {
    const abx = b[0] - a[0];
    const aby = b[1] - a[1];
    const apx = p[0] - a[0];
    const apy = p[1] - a[1];
    const ab2 = abx * abx + aby * aby;
    if (ab2 < 1e-12) return false;

    const cross = Math.abs(abx * apy - aby * apx);
    if (cross > 1e-4) return false;

    const dot = apx * abx + apy * aby;
    return dot >= -1e-6 && dot <= ab2 + 1e-6;
}

/**
 * Mean Value Coordinates for a point relative to a closed polygon cage.
 *
 * @param {number[]} p
 * @param {number[][]} cage
 * @returns {number[]}
 */
function computeMVC(p, cage) {
    const n = cage.length;

    for (let i = 0; i < n; i++) {
        const dx = cage[i][0] - p[0];
        const dy = cage[i][1] - p[1];
        if (Math.hypot(dx, dy) < 1e-8) {
            const oneHot = new Array(n).fill(0);
            oneHot[i] = 1;
            return oneHot;
        }
    }

    for (let i = 0; i < n; i++) {
        const j = (i + 1) % n;
        if (pointOnSegment(p, cage[i], cage[j])) {
            const ax = cage[i][0];
            const ay = cage[i][1];
            const bx = cage[j][0];
            const by = cage[j][1];
            const t = Math.max(0, Math.min(1, ((p[0] - ax) * (bx - ax) + (p[1] - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2)));

            const w = new Array(n).fill(0);
            w[i] = 1 - t;
            w[j] = t;
            return w;
        }
    }

    const r = [];
    const u = [];
    for (let i = 0; i < n; i++) {
        const dx = cage[i][0] - p[0];
        const dy = cage[i][1] - p[1];
        const ri = Math.max(Math.hypot(dx, dy), 1e-8);
        r.push(ri);
        u.push([dx / ri, dy / ri]);
    }

    const alpha = [];
    for (let i = 0; i < n; i++) {
        const j = (i + 1) % n;
        const cross = u[i][0] * u[j][1] - u[i][1] * u[j][0];
        const dot = u[i][0] * u[j][0] + u[i][1] * u[j][1];
        alpha.push(Math.atan2(cross, dot));
    }

    const w = [];
    for (let i = 0; i < n; i++) {
        const prev = (i + n - 1) % n;
        w.push((Math.tan(alpha[prev] / 2) + Math.tan(alpha[i] / 2)) / r[i]);
    }

    const sum = w.reduce((a, b) => a + b, 0);
    if (Math.abs(sum) < 1e-12) return new Array(n).fill(1 / n);
    return w.map((wi) => wi / sum);
}

/**
 * @param {CharacterPart[]} parts
 * @param {number[][]} cage
 * @returns {WeightedCharacter}
 */
function precomputeWeights(parts, cage) {
    const weights = parts.map((part) => part.points.map((p) => computeMVC(p, cage)));
    return { parts, weights };
}

/**
 * @param {number[]} w
 * @param {number[][]} cage
 * @returns {number[]}
 */
function blendPoint(w, cage) {
    let x = 0;
    let y = 0;
    for (let i = 0; i < cage.length; i++) {
        x += w[i] * cage[i][0];
        y += w[i] * cage[i][1];
    }
    return [x, y];
}

/**
 * @param {CanvasRenderingContext2D} context
 * @param {WeightedCharacter} weightedChar
 * @param {number[][]} cage
 */
function drawDeformedCharacter(context, weightedChar, cage) {
    const { parts, weights } = weightedChar;

    for (let pi = 0; pi < parts.length; pi++) {
        const part = parts[pi];
        const partWeights = weights[pi];
        if (partWeights.length < 2) continue;

        context.beginPath();
        for (let i = 0; i < partWeights.length; i++) {
            const p = blendPoint(partWeights[i], cage);
            if (i === 0) context.moveTo(p[0], p[1]);
            else context.lineTo(p[0], p[1]);
        }

        if (part.closed !== false) context.closePath();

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
 * @param {CanvasRenderingContext2D} context
 * @param {number[][]} cage
 */
function drawCage(context, cage) {
    context.beginPath();
    context.moveTo(cage[0][0], cage[0][1]);
    for (let i = 1; i < cage.length; i++) {
        context.lineTo(cage[i][0], cage[i][1]);
    }
    context.closePath();

    context.strokeStyle = "#2a8f2a";
    context.lineWidth = 2;
    context.setLineDash([8, 5]);
    context.stroke();
    context.setLineDash([]);

    for (const p of cage) {
        context.beginPath();
        context.arc(p[0], p[1], 7, 0, Math.PI * 2);
        context.fillStyle = "#2a8f2a";
        context.fill();
        context.strokeStyle = "#ffffff";
        context.lineWidth = 2;
        context.stroke();
    }
}

/**
 * @param {HTMLCanvasElement} canvas
 * @param {CharacterPart[]} initialParts
 * @param {number[][]} initialCageRest
 */
function enableDragging(canvas, initialParts, initialCageRest) {
    const contextMaybe = canvas.getContext("2d");
    if (!contextMaybe) return;
    const context = contextMaybe;

    /** @type {number[][]} */
    let cageRest = initialCageRest.map((p) => [...p]);

    /** @type {number[][]} */
    let cage = cageRest.map((p) => [...p]);

    /** @type {CharacterPart[]} */
    let parts = initialParts;

    /** @type {WeightedCharacter} */
    let weightedChar = precomputeWeights(parts, cageRest);

    let dragging = -1;

    const centerX = canvas.width / 2;
    const centerY = canvas.height / 2;

    function draw() {
        context.clearRect(0, 0, canvas.width, canvas.height);
        context.save();
        context.translate(centerX, centerY);

        drawDeformedCharacter(context, weightedChar, cage);
        drawCage(context, cage);

        context.restore();
    }

    /** @param {PointerEvent} e */
    function toLocal(e) {
        const rect = canvas.getBoundingClientRect();
        const sx = canvas.width / rect.width;
        const sy = canvas.height / rect.height;
        const x = (e.clientX - rect.left) * sx;
        const y = (e.clientY - rect.top) * sy;
        return [x - centerX, y - centerY];
    }

    canvas.addEventListener("pointerdown", (e) => {
        const [mx, my] = toLocal(e);
        let best = -1;
        let bestDist2 = 12 * 12;

        for (let i = 0; i < cage.length; i++) {
            const dx = cage[i][0] - mx;
            const dy = cage[i][1] - my;
            const d2 = dx * dx + dy * dy;
            if (d2 < bestDist2) {
                best = i;
                bestDist2 = d2;
            }
        }

        if (best >= 0) {
            dragging = best;
            canvas.setPointerCapture(e.pointerId);
            canvas.style.cursor = "grabbing";
            e.preventDefault();
        }
    });

    canvas.addEventListener("pointermove", (e) => {
        const [mx, my] = toLocal(e);

        if (dragging >= 0) {
            cage[dragging][0] = mx;
            cage[dragging][1] = my;
            draw();
            return;
        }

        const over = cage.some((p) => ((p[0] - mx) ** 2 + (p[1] - my) ** 2) < 12 * 12);
        canvas.style.cursor = over ? "grab" : "default";
    });

    function stopDrag() {
        dragging = -1;
        canvas.style.cursor = "default";
    }

    canvas.addEventListener("pointerup", stopDrag);
    canvas.addEventListener("pointercancel", stopDrag);
    canvas.addEventListener("pointerleave", () => {
        if (dragging < 0) canvas.style.cursor = "default";
    });

    const resetButton = document.getElementById("mvc-cage-reset");
    if (resetButton instanceof HTMLButtonElement) {
        resetButton.onclick = () => {
            cage = cageRest.map((p) => [...p]);
            draw();
        };
    }

    draw();

    return {
        /**
         * @param {CharacterPart[]} newParts
         * @param {number[][]} newCageRest
         */
        setModel(newParts, newCageRest) {
            parts = newParts;
            cageRest = newCageRest.map((p) => [...p]);
            cage = cageRest.map((p) => [...p]);
            weightedChar = precomputeWeights(parts, cageRest);
            draw();
        },
        /**
         * @param {number[][]} newCageRest
         */
        setCageRest(newCageRest) {
            cageRest = newCageRest.map((p) => [...p]);
            cage = cageRest.map((p) => [...p]);
            weightedChar = precomputeWeights(parts, cageRest);
            draw();
        }
    };
}

export async function initMVCCageDemo() {
    const canvas = document.getElementById("mvc-cage-canvas");
    if (!(canvas instanceof HTMLCanvasElement)) return;

    const select = document.getElementById("mvc-cage-select");
    const characterSelect = document.getElementById("mvc-character-select");

    const fallbackOctopusCageRest = [
        [-250, -170],
        [0, -250],
        [250, -170],
        [280, 40],
        [180, 250],
        [-180, 250],
        [-280, 40]
    ];

    const fallbackGingerCageRest = [
        [-240, -260],
        [10, -290],
        [240, -250],
        [280, -80],
        [220, 240],
        [0, 300],
        [-220, 240],
        [-280, -80]
    ];

    /**
     * @param {"octopus" | "gingerbreadman"} kind
     */
    async function loadModel(kind) {
        if (kind === "gingerbreadman") {
            const parts = (await loadGingerbreadRestParts()) || OCTOPUS_REST_PARTS;
            /** @type {CageCandidate[]} */
            const cages = (await loadCagesFromGingerbreadSVG()) || [{ points: fallbackGingerCageRest, label: "Fallback cage" }];
            return { parts, cages };
        }

        /** @type {CageCandidate[]} */
        const cages = (await loadCagesFromSimpleOctopusSVG()) || [{ points: fallbackOctopusCageRest, label: "Fallback cage" }];
        return { parts: OCTOPUS_REST_PARTS, cages };
    }

    let activeKind = "octopus";
    if (characterSelect instanceof HTMLSelectElement && characterSelect.value === "gingerbreadman") {
        activeKind = "gingerbreadman";
    }

    let model = await loadModel(/** @type {"octopus" | "gingerbreadman"} */ (activeKind));
    const samplePoints = model.parts.flatMap((part) => part.points);
    const initialIndex = chooseDefaultCageIndex(model.cages, samplePoints);
    const initialCage = model.cages[initialIndex] || model.cages[0];

    const controllerMaybe = enableDragging(canvas, model.parts, initialCage.points);
    if (!controllerMaybe) return;
    const controller = controllerMaybe;

    /**
     * @param {CharacterPart[]} parts
     * @param {CageCandidate[]} cages
     */
    function applyModel(parts, cages) {
        const modelSamplePoints = parts.flatMap((part) => part.points);
        const bestIndex = chooseDefaultCageIndex(cages, modelSamplePoints);
        const chosen = cages[bestIndex] || cages[0];
        if (!chosen) return;

        controller.setModel(parts, chosen.points);

        if (select instanceof HTMLSelectElement) {
            select.innerHTML = "";
            cages.forEach((candidate, i) => {
                const option = document.createElement("option");
                option.value = String(i);
                option.textContent = candidate.label;
                select.appendChild(option);
            });

            select.value = String(bestIndex);
            select.onchange = () => {
                const idx = Number(select.value);
                const selectedCage = cages[idx];
                if (!selectedCage) return;
                controller.setCageRest(selectedCage.points);
            };
        }
    }

    applyModel(model.parts, model.cages);

    if (characterSelect instanceof HTMLSelectElement) {
        characterSelect.onchange = async () => {
            const selected = characterSelect.value === "gingerbreadman" ? "gingerbreadman" : "octopus";
            model = await loadModel(/** @type {"octopus" | "gingerbreadman"} */ (selected));
            applyModel(model.parts, model.cages);
        };
    }
}
