import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';

const SEGMENT_HEIGHT = 10;
const TOTAL_HEIGHT = SEGMENT_HEIGHT * 2;
const TUBE_RADIUS = 2;
const VIEW_WIDTH = 430;
const VIEW_HEIGHT = 600;

// --- Scene Setup ---
const scene = new THREE.Scene();
scene.background = new THREE.Color(0x333333);

const camera = new THREE.PerspectiveCamera(45, VIEW_WIDTH / VIEW_HEIGHT, 0.1, 100);
camera.position.set(0, 0, 25);

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setSize(VIEW_WIDTH, VIEW_HEIGHT);

const viewportElement = document.getElementById('viewport');
if (viewportElement) {
    viewportElement.appendChild(renderer.domElement);
} else {
    document.body.appendChild(renderer.domElement);
}

const controls = new OrbitControls(camera, renderer.domElement);

// Lighting
const ambientLight = new THREE.AmbientLight(0xffffff, 0.5);
scene.add(ambientLight);
const dirLight = new THREE.DirectionalLight(0xffffff, 1);
dirLight.position.set(10, 10, 10);
scene.add(dirLight);

// --- App State ---
let isSmoothSkinning = true;
let showWeightColors = true;
let useJointPivot = true;
let useBoxTube = true;
let bendAngle = 0;
let twistAngle = 0;

// --- Skeleton Setup ---
const rootBone = new THREE.Bone();
const childBone = new THREE.Bone();
rootBone.add(childBone);
const skeleton = new THREE.Skeleton([rootBone, childBone]);

let geometry = createGeometry();
let positionAttribute = geometry.attributes.position;

// Function to update weights and colors dynamically
function updateGeometryAttributes() {
    const weightsArray = [];
    const colorsArray = [];

    const colorRoot = new THREE.Color(0xff0000);   // Red for Bone 0
    const colorChild = new THREE.Color(0x0000ff);  // Blue for Bone 1
    const colorDefault = new THREE.Color(0xaaaaaa); // Gray for solid color

    for (let i = 0; i < positionAttribute.count; i++) {
        const vertexY = positionAttribute.getY(i);

        // Normalize Y coordinate from 0 (bottom) to 1 (top)
        const t = (vertexY + SEGMENT_HEIGHT) / TOTAL_HEIGHT;

        let weightRoot, weightChild;

        if (isSmoothSkinning) {
            // Linear blend
            weightRoot = 1 - t;
            weightChild = t;
        } else {
            // Rigid skinning: 100% to the closest bone
            weightRoot = t <= 0.5 ? 1.0 : 0.0;
            weightChild = t <= 0.5 ? 0.0 : 1.0;
        }

        weightsArray.push(weightRoot, weightChild, 0, 0);

        // Handle vertex colors based on weights
        if (showWeightColors) {
            const r = colorRoot.r * weightRoot + colorChild.r * weightChild;
            const g = colorRoot.g * weightRoot + colorChild.g * weightChild;
            const b = colorRoot.b * weightRoot + colorChild.b * weightChild;
            colorsArray.push(r, g, b);
        } else {
            colorsArray.push(colorDefault.r, colorDefault.g, colorDefault.b);
        }
    }

    geometry.setAttribute('skinWeight', new THREE.Float32BufferAttribute(weightsArray, 4));
    geometry.setAttribute('color', new THREE.Float32BufferAttribute(colorsArray, 3));
    geometry.attributes.skinWeight.needsUpdate = true;
    geometry.attributes.color.needsUpdate = true;
}

function createGeometry() {
    const nextGeometry = useBoxTube
        ? new THREE.BoxGeometry(TUBE_RADIUS * 2, TOTAL_HEIGHT, TUBE_RADIUS * 2, 6, 20, 6)
        : new THREE.CylinderGeometry(TUBE_RADIUS, TUBE_RADIUS, TOTAL_HEIGHT, 16, 20);

    const nextPositions = nextGeometry.attributes.position;
    const skinIndices = [];

    for (let i = 0; i < nextPositions.count; i++) {
        // 0 = rootBone, 1 = childBone
        skinIndices.push(0, 1, 0, 0);
    }

    nextGeometry.setAttribute('skinIndex', new THREE.Uint16BufferAttribute(skinIndices, 4));
    return nextGeometry;
}

function rebuildMeshGeometry() {
    const oldGeometry = geometry;
    geometry = createGeometry();
    positionAttribute = geometry.attributes.position;
    updateGeometryAttributes();
    skinnedMesh.geometry = geometry;
    oldGeometry.dispose();
}

// --- Material & Mesh Setup ---
const material = new THREE.MeshStandardMaterial({
    vertexColors: true, // Crucial for showing our custom colors
    wireframe: false,
    side: THREE.DoubleSide
});

const skinnedMesh = new THREE.SkinnedMesh(geometry, material);
skinnedMesh.add(rootBone);
skinnedMesh.bind(skeleton);
scene.add(skinnedMesh);

// Skeleton Helper to visualize bones
const skeletonHelper = new THREE.SkeletonHelper(skinnedMesh);
const skeletonHelperMaterial = /** @type {THREE.LineBasicMaterial} */ (skeletonHelper.material);
skeletonHelperMaterial.linewidth = 3;
skeletonHelperMaterial.depthTest = false;
skeletonHelperMaterial.transparent = true;
skeletonHelperMaterial.opacity = 0.9;
scene.add(skeletonHelper);

/** @param {number} size */
function createBoneFrame(size) {
    const frame = new THREE.Group();

    // Axes + a small wire cube at the origin to make each local frame obvious.
    const axes = new THREE.AxesHelper(size);
    const cube = new THREE.LineSegments(
        new THREE.EdgesGeometry(new THREE.BoxGeometry(size * 0.35, size * 0.35, size * 0.35)),
        new THREE.LineBasicMaterial({ color: 0xffffff })
    );

    frame.add(axes);
    frame.add(cube);

    const axesMaterial = /** @type {THREE.LineBasicMaterial} */ (axes.material);
    const cubeMaterial = /** @type {THREE.LineBasicMaterial} */ (cube.material);
    axesMaterial.depthTest = false;
    axesMaterial.transparent = true;
    axesMaterial.opacity = 0.95;
    cubeMaterial.depthTest = false;
    cubeMaterial.transparent = true;
    cubeMaterial.opacity = 0.95;

    return frame;
}

const rootFrame = createBoneFrame(2.5);
const childFrame = createBoneFrame(2.5);
rootBone.add(rootFrame);
childBone.add(childFrame);

function applyBoneRotation() {
    childBone.rotation.set(0, twistAngle, bendAngle);
}

function resetAngles() {
    bendAngle = 0;
    twistAngle = 0;

    if (slider) {
        slider.value = '0';
    }

    if (twistSlider) {
        twistSlider.value = '0';
    }

    applyBoneRotation();
}

function updateBoneRestPose() {
    // Root starts at the bottom of the mesh so the helper line tracks the segment correctly.
    rootBone.position.set(0, -SEGMENT_HEIGHT, 0);

    // Child pivot mode switches between upper-segment center and the connection point.
    childBone.position.set(0, useJointPivot ? SEGMENT_HEIGHT : SEGMENT_HEIGHT + SEGMENT_HEIGHT / 2, 0);
    applyBoneRotation();

    // Recompute bind matrices so skinning uses the selected rest pose.
    skeleton.calculateInverses();
    skinnedMesh.bind(skeleton);
}

// Initial setup
updateGeometryAttributes();
updateBoneRestPose();

// --- UI Logic & Event Listeners ---
const slider = /** @type {HTMLInputElement | null} */ (document.getElementById('joint-slider'));
const twistSlider = /** @type {HTMLInputElement | null} */ (document.getElementById('twist-slider'));

if (slider) {
    slider.addEventListener('input', () => {
        bendAngle = Number(slider.value) * (Math.PI / 180);
        applyBoneRotation();
    });
}

if (twistSlider) {
    twistSlider.addEventListener('input', () => {
        twistAngle = Number(twistSlider.value) * (Math.PI / 180);
        applyBoneRotation();
    });
}

// Helper function to manage button active states
/** @param {string} activeId @param {string} inactiveId */
function setActiveButton(activeId, inactiveId) {
    const active = document.getElementById(activeId);
    const inactive = document.getElementById(inactiveId);

    if (active) {
        active.classList.add('active');
    }

    if (inactive) {
        inactive.classList.remove('active');
    }
}

/** @param {string} id @param {() => void} callback */
function onClick(id, callback) {
    const element = document.getElementById(id);
    if (element) {
        element.addEventListener('click', callback);
    }
}

// Skinning Mode Toggles
onClick('btn-smooth', () => {
    isSmoothSkinning = true;
    setActiveButton('btn-smooth', 'btn-rigid');
    updateGeometryAttributes();
});

onClick('btn-rigid', () => {
    isSmoothSkinning = false;
    setActiveButton('btn-rigid', 'btn-smooth');
    updateGeometryAttributes();
});

// Mesh Rendering Toggles
onClick('btn-wireframe', () => {
    material.wireframe = true;
    setActiveButton('btn-wireframe', 'btn-solid');
});

onClick('btn-solid', () => {
    material.wireframe = false;
    setActiveButton('btn-solid', 'btn-wireframe');
});

// Color Mode Toggles
onClick('btn-color-solid', () => {
    showWeightColors = false;
    setActiveButton('btn-color-solid', 'btn-color-weights');
    updateGeometryAttributes();
});

onClick('btn-color-weights', () => {
    showWeightColors = true;
    setActiveButton('btn-color-weights', 'btn-color-solid');
    updateGeometryAttributes();
});

// Pivot Mode Toggles
onClick('btn-pivot-center', () => {
    useJointPivot = false;
    setActiveButton('btn-pivot-center', 'btn-pivot-joint');
    resetAngles();
    updateBoneRestPose();
});

onClick('btn-pivot-joint', () => {
    useJointPivot = true;
    setActiveButton('btn-pivot-joint', 'btn-pivot-center');
    resetAngles();
    updateBoneRestPose();
});

// Tube Shape Toggles
onClick('btn-shape-cylinder', () => {
    useBoxTube = false;
    setActiveButton('btn-shape-cylinder', 'btn-shape-box');
    rebuildMeshGeometry();
});

onClick('btn-shape-box', () => {
    useBoxTube = true;
    setActiveButton('btn-shape-box', 'btn-shape-cylinder');
    rebuildMeshGeometry();
});

function applyInitialDefaults() {
    // Force startup visuals to match default button states.
    showWeightColors = true;
    setActiveButton('btn-color-weights', 'btn-color-solid');

    useBoxTube = true;
    setActiveButton('btn-shape-box', 'btn-shape-cylinder');
    rebuildMeshGeometry();
}

applyInitialDefaults();

// --- Render Loop ---
function animate() {
    requestAnimationFrame(animate);
    controls.update();
    renderer.render(scene, camera);
}

animate();