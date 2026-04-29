import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';

// Simple skinning demo implemented by GitHub Copilot (GPT-5.3-Codex), directed by course staff.

const VIEW_WIDTH = 580;
const VIEW_HEIGHT = 420;
const SEGMENT_HEIGHT = 4;
const TOTAL_HEIGHT = SEGMENT_HEIGHT * 2;

// @@Snippet:scene
const scene = new THREE.Scene();
scene.background = new THREE.Color(0x2b2b2b);

const camera = new THREE.PerspectiveCamera(45, VIEW_WIDTH / VIEW_HEIGHT, 0.1, 100);
camera.position.set(0, 0, 14);

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setSize(VIEW_WIDTH, VIEW_HEIGHT);

const viewport = document.getElementById('viewport');
if (viewport) {
    viewport.appendChild(renderer.domElement);
} else {
    document.body.appendChild(renderer.domElement);
}

const controls = new OrbitControls(camera, renderer.domElement);

scene.add(new THREE.AmbientLight(0xffffff, 0.55));
const key = new THREE.DirectionalLight(0xffffff, 1.0);
key.position.set(8, 10, 7);
scene.add(key);
// @@Snippet:end

// @@Snippet:geometry
const geometry = new THREE.CylinderGeometry(1.2, 1.2, TOTAL_HEIGHT, 18, 16);
const positions = geometry.attributes.position;

// Geometry must have enough segments along height for smooth bending.
// @@Snippet:end

// @@Snippet:bones
const rootBone = new THREE.Bone();
const childBone = new THREE.Bone();

rootBone.position.set(0, -SEGMENT_HEIGHT, 0);
childBone.position.set(0, SEGMENT_HEIGHT, 0);
rootBone.add(childBone);

// The skeleton contains the bones
const skeleton = new THREE.Skeleton([rootBone, childBone]);
// @@Snippet:end

// @@Snippet:skinning-data
const skinIndices = [];
const skinWeights = [];
const weightColors = [];

for (let i = 0; i < positions.count; i++) {
    const y = positions.getY(i);
    const t = THREE.MathUtils.clamp((y + SEGMENT_HEIGHT) / TOTAL_HEIGHT, 0, 1);

    const rootWeight = 1 - t;
    const childWeight = t;

    // Two influences per vertex: rootBone index 0 and childBone index 1.
    skinIndices.push(0, 1, 0, 0);

    skinWeights.push(rootWeight, childWeight, 0, 0);

    // Color vertices red->blue so students can see the weight blend directly.
    weightColors.push(rootWeight, 0, childWeight);
}

geometry.setAttribute('skinIndex', new THREE.Uint16BufferAttribute(skinIndices, 4));
geometry.setAttribute('skinWeight', new THREE.Float32BufferAttribute(skinWeights, 4));
geometry.setAttribute('color', new THREE.Float32BufferAttribute(weightColors, 3));
// @@Snippet:end

// @@Snippet:bind
const material = new THREE.MeshStandardMaterial({
    vertexColors: true,
    wireframe: false,
    side: THREE.DoubleSide
});

const skinnedMesh = new THREE.SkinnedMesh(geometry, material);
skinnedMesh.add(rootBone);
skinnedMesh.bind(skeleton);
scene.add(skinnedMesh);
// @@Snippet:end

const helper = new THREE.SkeletonHelper(skinnedMesh);
const helperMaterial = /** @type {THREE.LineBasicMaterial} */ (helper.material);
helperMaterial.depthTest = false;
helperMaterial.transparent = true;
helperMaterial.opacity = 0.9;
scene.add(helper);

// Axes make bone orientation changes explicit, while SkeletonHelper shows connectivity.
rootBone.add(new THREE.AxesHelper(0.9));
childBone.add(new THREE.AxesHelper(0.9));

// @@Snippet:ui
const bendSlider = /** @type {HTMLInputElement | null} */ (document.getElementById('bend-slider'));
if (bendSlider) {
    bendSlider.addEventListener('input', () => {
        const angle = THREE.MathUtils.degToRad(Number(bendSlider.value));
        childBone.rotation.z = angle;
    });
}
// @@Snippet:end

function animate() {
    requestAnimationFrame(animate);
    controls.update();
    renderer.render(scene, camera);
}

animate();
