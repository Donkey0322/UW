const canvas = /** @type {HTMLCanvasElement | null} */ (document.getElementById('view'));
const readout = document.getElementById('readout');

const sliderIds = ['w-pinch-tb', 'w-pinch-lr', 'w-circle', 'w-rot90', 'w-rot180'];
const sliders = sliderIds.map((id) => /** @type {HTMLInputElement | null} */ (document.getElementById(id)));
const baseSlider = /** @type {HTMLInputElement | null} */ (document.getElementById('w-base'));
const valueLabels = sliderIds.map((id) => document.getElementById(`v-${id}`));
const baseValueLabel = document.getElementById('v-w-base');

const computeBaseButton = document.getElementById('btn-compute-base');
const normalizeButton = document.getElementById('btn-normalize');
const resetButton = document.getElementById('btn-reset');

const HALF_SIZE = 120;
const CORNER_RADIUS = Math.sqrt(2) * HALF_SIZE;
const ARC_DEPTH = 70;
const EPS = 1e-6;

let computeBaseWeight = true;

function makeBasePoints() {
    const points = [];
    const step = (HALF_SIZE * 2) / 4;

    for (let i = 0; i <= 4; i++) {
        points.push({ x: -HALF_SIZE + i * step, y: HALF_SIZE });
    }
    for (let i = 1; i <= 4; i++) {
        points.push({ x: HALF_SIZE, y: HALF_SIZE - i * step });
    }
    for (let i = 1; i <= 4; i++) {
        points.push({ x: HALF_SIZE - i * step, y: -HALF_SIZE });
    }
    for (let i = 1; i <= 3; i++) {
        points.push({ x: -HALF_SIZE, y: -HALF_SIZE + i * step });
    }

    points.push({ x: 0, y: 0 });
    return points;
}

const base = makeBasePoints();
const centerIndex = base.length - 1;
const ringCount = centerIndex;

const triangles = [];
for (let i = 0; i < ringCount; i++) {
    triangles.push([centerIndex, i, (i + 1) % ringCount]);
}

const triangleStyleFlags = triangles.map((tri, i) => {
    const g0 = base[tri[0]];
    const g1 = base[tri[1]];
    const g2 = base[tri[2]];
    const centroidX = (g0.x + g1.x + g2.x) / 3;
    const centroidY = (g0.y + g1.y + g2.y) / 3;
    return {
        isDarkTriangle: i % 2 !== 0,
        inUpperLeft: centroidX < 0 && centroidY > 0
    };
});

const pointStyleFlags = base.map((p, i) => ({
    isDarkPoint: i % 2 !== 0,
    inUpperLeft: p.x < 0 && p.y > 0
}));

function almostEq(a, b) {
    return Math.abs(a - b) < EPS;
}

function isCornerPoint(p) {
    return almostEq(Math.abs(p.x), HALF_SIZE) && almostEq(Math.abs(p.y), HALF_SIZE);
}

function sideOfPoint(p) {
    if (almostEq(p.y, HALF_SIZE)) {
        return 'top';
    }
    if (almostEq(p.x, HALF_SIZE)) {
        return 'right';
    }
    if (almostEq(p.y, -HALF_SIZE)) {
        return 'bottom';
    }
    if (almostEq(p.x, -HALF_SIZE)) {
        return 'left';
    }
    return 'inner';
}

function mapPoints(fn) {
    return base.map((p, index) => {
        if (index === centerIndex) {
            return { x: 0, y: 0 };
        }
        return fn(p);
    });
}

const targetPinchTB = mapPoints((p) => {
    if (isCornerPoint(p)) {
        return { x: p.x, y: p.y };
    }

    const side = sideOfPoint(p);
    if (side === 'top' || side === 'bottom') {
        const arc = Math.sqrt(Math.max(0, 1 - Math.pow(p.x / HALF_SIZE, 2)));
        if (side === 'top') {
            return { x: p.x, y: HALF_SIZE - ARC_DEPTH * arc };
        }
        return { x: p.x, y: -HALF_SIZE + ARC_DEPTH * arc };
    }

    return { x: p.x, y: p.y };
});

const targetPinchLR = mapPoints((p) => {
    if (isCornerPoint(p)) {
        return { x: p.x, y: p.y };
    }

    const side = sideOfPoint(p);
    if (side === 'left' || side === 'right') {
        const arc = Math.sqrt(Math.max(0, 1 - Math.pow(p.y / HALF_SIZE, 2)));
        if (side === 'right') {
            return { x: HALF_SIZE - ARC_DEPTH * arc, y: p.y };
        }
        return { x: -HALF_SIZE + ARC_DEPTH * arc, y: p.y };
    }

    return { x: p.x, y: p.y };
});

const targetCircle = mapPoints((p) => {
    const r = Math.hypot(p.x, p.y);
    if (r < 1e-6) {
        return { x: p.x, y: p.y };
    }

    const scale = CORNER_RADIUS / r;
    return { x: p.x * scale, y: p.y * scale };
});

const targetRot90 = mapPoints((p) => ({ x: p.y, y: -p.x }));
const targetRot180 = mapPoints((p) => ({ x: -p.x, y: -p.y }));

const targets = [targetPinchTB, targetPinchLR, targetCircle, targetRot90, targetRot180];
const targetNames = ['Pinch TB', 'Pinch LR', 'Circle', 'Rot 90 CW', 'Rot 180 CW'];

function getWeights() {
    return sliders.map((s) => (s ? Number(s.value) : 0));
}

function setWeights(weights) {
    for (let i = 0; i < sliders.length; i++) {
        if (sliders[i]) {
            sliders[i].value = String(weights[i]);
        }
    }
    updateValueLabels();
}

function getManualBaseWeight() {
    return baseSlider ? Number(baseSlider.value) : 1;
}

function setBaseWeight(value) {
    if (baseSlider) {
        baseSlider.value = String(value);
    }
    updateValueLabels();
}

function updateValueLabels() {
    for (let i = 0; i < sliders.length; i++) {
        if (valueLabels[i] && sliders[i]) {
            valueLabels[i].textContent = Number(sliders[i].value).toFixed(2);
        }
    }

    if (baseValueLabel && baseSlider) {
        baseValueLabel.textContent = Number(baseSlider.value).toFixed(2);
    }
}

function combineDirect(weights, baseWeight) {
    const out = base.map((p, index) => {
        let x = baseWeight * p.x;
        let y = baseWeight * p.y;

        for (let t = 0; t < targets.length; t++) {
            x += weights[t] * targets[t][index].x;
            y += weights[t] * targets[t][index].y;
        }

        return { x, y };
    });

    return out;
}

function drawMesh(ctx, points, left, top, size, title, options = {}) {
    const bg = options.bg || '#222428';
    const edgeColor = options.edge || '#cfd2d8';
    const showGhost = options.ghost || null;

    ctx.save();
    ctx.translate(left, top);
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, size, size);

    const scale = (size * 0.38) / CORNER_RADIUS;
    const toCanvas = (p) => ({ x: size * 0.5 + p.x * scale, y: size * 0.5 - p.y * scale });

    if (showGhost) {
        ctx.strokeStyle = '#9aa0a7';
        ctx.lineWidth = 1;
        ctx.setLineDash([4, 4]);
        ctx.beginPath();
        for (let i = 0; i < ringCount; i++) {
            const q = toCanvas(showGhost[i]);
            if (i === 0) {
                ctx.moveTo(q.x, q.y);
            } else {
                ctx.lineTo(q.x, q.y);
            }
        }
        ctx.closePath();
        ctx.stroke();
        ctx.setLineDash([]);
    }

    for (let i = 0; i < triangles.length; i++) {
        const tri = triangles[i];
        const p0 = toCanvas(points[tri[0]]);
        const p1 = toCanvas(points[tri[1]]);
        const p2 = toCanvas(points[tri[2]]);

        const inUpperLeft = triangleStyleFlags[i].inUpperLeft;
        const isDarkTriangle = triangleStyleFlags[i].isDarkTriangle;

        if (isDarkTriangle && inUpperLeft) {
            ctx.fillStyle = '#687ea1';
        } else {
            ctx.fillStyle = i % 2 === 0 ? '#9ca0a6' : '#868b92';
        }
        ctx.beginPath();
        ctx.moveTo(p0.x, p0.y);
        ctx.lineTo(p1.x, p1.y);
        ctx.lineTo(p2.x, p2.y);
        ctx.closePath();
        ctx.fill();
    }

    ctx.strokeStyle = edgeColor;
    ctx.lineWidth = 1.2;
    for (const tri of triangles) {
        const p0 = toCanvas(points[tri[0]]);
        const p1 = toCanvas(points[tri[1]]);
        const p2 = toCanvas(points[tri[2]]);
        ctx.beginPath();
        ctx.moveTo(p0.x, p0.y);
        ctx.lineTo(p1.x, p1.y);
        ctx.lineTo(p2.x, p2.y);
        ctx.closePath();
        ctx.stroke();
    }

    for (let i = 0; i < points.length; i++) {
        const q = toCanvas(points[i]);
        if (i === centerIndex) {
            ctx.fillStyle = '#f3f3f3';
            ctx.beginPath();
            ctx.arc(q.x, q.y, 4.5, 0, Math.PI * 2);
            ctx.fill();
        } else {
            const inUpperLeft = pointStyleFlags[i].inUpperLeft;
            const isDarkPoint = pointStyleFlags[i].isDarkPoint;
            if (isDarkPoint && inUpperLeft) {
                ctx.fillStyle = '#89a1c1';
            } else {
                ctx.fillStyle = i % 2 === 0 ? '#d6d6d6' : '#a9a9a9';
            }
            ctx.beginPath();
            ctx.arc(q.x, q.y, 3.6, 0, Math.PI * 2);
            ctx.fill();
        }
    }

    ctx.fillStyle = '#e8e8e8';
    ctx.font = '13px sans-serif';
    ctx.fillText(title, 8, 18);
    ctx.restore();
}

function render() {
    if (!canvas) {
        return;
    }

    const ctx = canvas.getContext('2d');
    if (!ctx) {
        return;
    }

    const weights = getWeights();
    const sum = weights.reduce((a, b) => a + b, 0);
    const computedBaseWeight = 1 - sum;
    const baseWeight = computeBaseWeight ? computedBaseWeight : getManualBaseWeight();
    const totalWeight = baseWeight + sum;
    const combined = combineDirect(weights, baseWeight);

    if (computeBaseWeight) {
        setBaseWeight(computedBaseWeight);
    } else {
        updateValueLabels();
    }

    ctx.clearRect(0, 0, canvas.width, canvas.height);

    const topY = 10;
    const miniSize = 99;
    const gap = 8;
    const left0 = 7;

    drawMesh(ctx, base, left0, topY, miniSize, 'Base', { edge: '#bcc2c9' });
    for (let i = 0; i < targets.length; i++) {
        drawMesh(ctx, targets[i], left0 + (i + 1) * (miniSize + gap), topY, miniSize, targetNames[i], {
            edge: '#d9d9d9'
        });
    }

    const resultSize = 320;
    const resultLeft = 170;
    const resultTop = 128;

    drawMesh(ctx, combined, resultLeft, resultTop, resultSize, 'Direct morph result', {
        ghost: base,
        edge: '#f0f0f0'
    });

    if (readout) {
        readout.textContent = `sum(target weights) = ${sum.toFixed(2)} | base weight = ${baseWeight.toFixed(2)} | sum(all weights) = ${totalWeight.toFixed(2)} | mode = ${computeBaseWeight ? 'compute base = 1 - sum' : 'manual base slider'} | p = baseWeight·base + Σ(wᵢ·targetᵢ)`;
    }
}

function setComputeBaseMode(enabled) {
    computeBaseWeight = enabled;
    if (baseSlider) {
        baseSlider.disabled = enabled;
    }
    if (computeBaseButton) {
        computeBaseButton.textContent = enabled
            ? 'Mode: Compute Base = 1 - Sum'
            : 'Mode: Manual Base Slider';
    }
}

for (const slider of sliders) {
    if (slider) {
        slider.addEventListener('input', render);
    }
}

if (baseSlider) {
    baseSlider.addEventListener('input', () => {
        updateValueLabels();
        render();
    });
}

if (computeBaseButton) {
    computeBaseButton.addEventListener('click', () => {
        setComputeBaseMode(!computeBaseWeight);
        render();
    });
}

if (normalizeButton) {
    normalizeButton.addEventListener('click', () => {
        const weights = getWeights();
        const sum = weights.reduce((a, b) => a + b, 0);
        if (Math.abs(sum) > 1e-6) {
            setWeights(weights.map((w) => w / sum));
            render();
        }
    });
}

if (resetButton) {
    resetButton.addEventListener('click', () => {
        setWeights([0, 0, 0, 0, 0]);
        setBaseWeight(1);
        render();
    });
}

setComputeBaseMode(true);
updateValueLabels();
render();
