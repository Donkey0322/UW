import * as THREE from 'three/webgpu';

const viewport = document.getElementById('viewport');
const pinchTBSlider = /** @type {HTMLInputElement | null} */ (document.getElementById('w-pinch-tb'));
const pinchLRSlider = /** @type {HTMLInputElement | null} */ (document.getElementById('w-pinch-lr'));
const pinchTBValue = document.getElementById('v-w-pinch-tb');
const pinchLRValue = document.getElementById('v-w-pinch-lr');
const resetButton = document.getElementById('btn-reset');

const VIEW_WIDTH = 660;
const VIEW_HEIGHT = 420;
const HALF_SIZE = 120;
const ARC_DEPTH = 70;
const EPS = 1e-6;

// ---------- Scene ----------
// Boilerplate rendering setup. The walkthrough focuses on blendshape-specific pieces below.
const scene = new THREE.Scene();
scene.background = new THREE.Color(0x2b2b2b);

const aspect = VIEW_WIDTH / VIEW_HEIGHT;
const camHeight = 360;
const camera = new THREE.OrthographicCamera(
    -camHeight * aspect,
    camHeight * aspect,
    camHeight,
    -camHeight,
    0.1,
    1000
);
camera.position.set(0, 0, 10);

const renderer = new THREE.WebGPURenderer({ antialias: true });
renderer.setSize(VIEW_WIDTH, VIEW_HEIGHT);
if (viewport) {
    viewport.appendChild(renderer.domElement);
}

/** @param {THREE.WebGPURenderer} r */
async function initWebGPURenderer(r) {
    const initCapable = /** @type {{ init?: () => Promise<void> }} */ (r);
    if (typeof initCapable.init === 'function') {
        await initCapable.init();
    }
}

// ---------- Base mesh topology ----------
// Build a 2D square ring with 5 points per side plus one center point.
// This keeps correspondence easy: each target has the same point ordering.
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

const indexArray = [];
for (let i = 0; i < ringCount; i++) {
    indexArray.push(centerIndex, i, (i + 1) % ringCount);
}

/** @param {number} a @param {number} b */
function almostEq(a, b) {
    return Math.abs(a - b) < EPS;
}

/** @param {{x:number,y:number}} p */
function isCornerPoint(p) {
    return almostEq(Math.abs(p.x), HALF_SIZE) && almostEq(Math.abs(p.y), HALF_SIZE);
}

/** @param {{x:number,y:number}} p */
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

/** @param {(p:{x:number,y:number}) => {x:number,y:number}} fn */
function mapPoints(fn) {
    return base.map((p, index) => {
        if (index === centerIndex) {
            return { x: 0, y: 0 };
        }
        return fn(p);
    });
}

// ---------- Two blendshape targets ----------
// Blendshape target #1: pinch top and bottom edges along an arc.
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

// Blendshape target #2: pinch left and right edges along an arc.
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

/** @param {Array<{x:number,y:number}>} points */
function pointsToFloat32(points) {
    const data = new Float32Array(points.length * 3);
    for (let i = 0; i < points.length; i++) {
        data[i * 3] = points[i].x;
        data[i * 3 + 1] = points[i].y;
        data[i * 3 + 2] = 0;
    }
    return data;
}

const basePositions = pointsToFloat32(base);
const pinchTBPositions = pointsToFloat32(targetPinchTB);
const pinchLRPositions = pointsToFloat32(targetPinchLR);

// ---------- Vertex colors ----------
const colors = new Float32Array(base.length * 3);
for (let i = 0; i < base.length; i++) {
    const p = base[i];
    const isCenter = i === centerIndex;
    const isDark = i % 2 !== 0;
    const inUpperLeft = p.x < 0 && p.y > 0;

    let c;
    if (isCenter) {
        c = [0.93, 0.93, 0.93];
    } else if (isDark && inUpperLeft) {
        // Slightly blue-tinted dark points in upper-left to make rotations easier to read.
        c = [0.26, 0.34, 0.5];
    } else if (isDark) {
        c = [0.34, 0.34, 0.34];
    } else {
        c = [0.78, 0.78, 0.78];
    }

    colors[i * 3] = c[0];
    colors[i * 3 + 1] = c[1];
    colors[i * 3 + 2] = c[2];
}

// ---------- Geometry + mesh ----------
// @@Snippet:morph-attributes
const geometry = new THREE.BufferGeometry();
geometry.setAttribute('position', new THREE.Float32BufferAttribute(basePositions, 3));
geometry.setAttribute('color', new THREE.Float32BufferAttribute(colors, 3));
geometry.setIndex(indexArray);
// This is the key blendshape registration step in three.js:
// each entry is a full alternative position buffer with the same vertex count/order.
geometry.morphAttributes.position = [
    new THREE.Float32BufferAttribute(pinchTBPositions, 3),
    new THREE.Float32BufferAttribute(pinchLRPositions, 3)
];
// @@Snippet:end

const material = new THREE.MeshBasicMaterial({
    vertexColors: true,
    side: THREE.DoubleSide
});

const mesh = new THREE.Mesh(geometry, material);
scene.add(mesh);

const edges = new THREE.LineSegments(
    new THREE.EdgesGeometry(geometry),
    new THREE.LineBasicMaterial({ color: 0xd9d9d9 })
);
edges.position.z = 0.01;
scene.add(edges);

// ---------- UI ----------
function updateLabels() {
    if (pinchTBValue && pinchTBSlider) {
        pinchTBValue.textContent = Number(pinchTBSlider.value).toFixed(2);
    }
    if (pinchLRValue && pinchLRSlider) {
        pinchLRValue.textContent = Number(pinchLRSlider.value).toFixed(2);
    }
}

// Runtime control: copy UI slider values into morphTargetInfluences.
// Index 0 controls pinchTB target, index 1 controls pinchLR target.
function updateMorphInfluences() {
    if (!mesh.morphTargetInfluences) {
        return;
    }

// @@Snippet:morph-influences
mesh.morphTargetInfluences[0] = pinchTBSlider ? Number(pinchTBSlider.value) : 0;
mesh.morphTargetInfluences[1] = pinchLRSlider ? Number(pinchLRSlider.value) : 0;
// @@Snippet:end

    updateLabels();
}

if (pinchTBSlider) {
    pinchTBSlider.addEventListener('input', updateMorphInfluences);
}
if (pinchLRSlider) {
    pinchLRSlider.addEventListener('input', updateMorphInfluences);
}

if (resetButton) {
    resetButton.addEventListener('click', () => {
        if (pinchTBSlider) {
            pinchTBSlider.value = '0';
        }
        if (pinchLRSlider) {
            pinchLRSlider.value = '0';
        }
        updateMorphInfluences();
    });
}

updateMorphInfluences();

function animate() {
    requestAnimationFrame(animate);
    renderer.render(scene, camera);
}

async function start() {
    await initWebGPURenderer(renderer);
    animate();
}

start();
