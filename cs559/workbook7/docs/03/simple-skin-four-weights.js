import * as THREE from 'three';

// Four-profile skinning comparison demo implemented by GitHub Copilot (GPT-5.3-Codex), directed by course staff.

const VIEW_WIDTH = 580;
const VIEW_HEIGHT = 320;
const SEGMENT_HEIGHT = 4;
const TOTAL_HEIGHT = SEGMENT_HEIGHT * 2;
const BOX_HALF_EXTENT = 1.2;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0xffffff);

const aspect = VIEW_WIDTH / VIEW_HEIGHT;
const frustumHeight = 12;
const camera = new THREE.OrthographicCamera(
    (-frustumHeight * aspect) / 2,
    (frustumHeight * aspect) / 2,
    frustumHeight / 2,
    -frustumHeight / 2,
    0.1,
    100
);
camera.position.set(0, 0, 24);
camera.lookAt(0, 0, 0);

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setSize(VIEW_WIDTH, VIEW_HEIGHT);

const viewport = document.getElementById('viewport');
if (viewport) {
    viewport.appendChild(renderer.domElement);
} else {
    document.body.appendChild(renderer.domElement);
}

scene.add(new THREE.AmbientLight(0xffffff, 0.55));
const key = new THREE.DirectionalLight(0xffffff, 1.0);
key.position.set(8, 10, 7);
scene.add(key);

/** @type {Array<{childBone: THREE.Bone}>} */
const rigs = [];

/**
 * Piecewise profile: rigid ends + smooth middle blend.
 * rigidTotal = fraction of full height that is fully rigid (split equally top/bottom).
 * @param {number} t
 * @param {number} rigidTotal
 */
function rootWeightPiecewise(t, rigidTotal) {
    const endRigid = rigidTotal / 2;
    const topRigidStart = 1 - endRigid;

    if (t <= endRigid) return 1;
    if (t >= topRigidStart) return 0;

    const local = (t - endRigid) / (topRigidStart - endRigid);
    return 1 - local;
}

/**
 * @param {number} t
 * @param {'rigid'|'linear'|'rapid50'|'rapid75'} profile
 */
function rootWeightForProfile(t, profile) {
    if (profile === 'rigid') return t <= 0.5 ? 1 : 0;
    if (profile === 'linear') return 1 - t;
    if (profile === 'rapid50') return rootWeightPiecewise(t, 0.5);
    if (profile === 'rapid75') return rootWeightPiecewise(t, 0.75);
    return 1 - t;
}

/** @param {'rigid'|'linear'|'rapid50'|'rapid75'} profile */
function makeGeometryForProfile(profile) {
    const geometry = new THREE.BoxGeometry(
        BOX_HALF_EXTENT * 2,
        TOTAL_HEIGHT,
        BOX_HALF_EXTENT * 2,
        6,
        24,
        6
    );

    const positions = geometry.attributes.position;
    const skinIndices = [];
    const skinWeights = [];
    const colors = [];

    for (let i = 0; i < positions.count; i++) {
        const y = positions.getY(i);
        const t = THREE.MathUtils.clamp((y + SEGMENT_HEIGHT) / TOTAL_HEIGHT, 0, 1);

        const w0 = rootWeightForProfile(t, profile);
        const w1 = 1 - w0;

        skinIndices.push(0, 1, 0, 0);
        skinWeights.push(w0, w1, 0, 0);

        // Red->Blue by weight, same coloring convention as simple-skin.
        colors.push(w0, 0, w1);
    }

    geometry.setAttribute('skinIndex', new THREE.Uint16BufferAttribute(skinIndices, 4));
    geometry.setAttribute('skinWeight', new THREE.Float32BufferAttribute(skinWeights, 4));
    geometry.setAttribute('color', new THREE.Float32BufferAttribute(colors, 3));

    return geometry;
}

/**
 * @param {number} x
 * @param {'rigid'|'linear'|'rapid50'|'rapid75'} profile
 */
function createRig(x, profile) {
    const rootBone = new THREE.Bone();
    const childBone = new THREE.Bone();
    const tipBone = new THREE.Bone();

    rootBone.position.set(0, -SEGMENT_HEIGHT, 0);
    childBone.position.set(0, SEGMENT_HEIGHT, 0);
    tipBone.position.set(0, SEGMENT_HEIGHT, 0);

    rootBone.add(childBone);
    childBone.add(tipBone);

    const skeleton = new THREE.Skeleton([rootBone, childBone, tipBone]);

    const geometry = makeGeometryForProfile(profile);
    const material = new THREE.MeshStandardMaterial({
        vertexColors: true,
        wireframe: false,
        side: THREE.DoubleSide
    });

    const skinnedMesh = new THREE.SkinnedMesh(geometry, material);
    skinnedMesh.position.set(x, 0, 0);
    skinnedMesh.add(rootBone);
    skinnedMesh.bind(skeleton);
    scene.add(skinnedMesh);

    const helper = new THREE.SkeletonHelper(skinnedMesh);
    const helperMaterial = /** @type {THREE.LineBasicMaterial} */ (helper.material);
    helperMaterial.depthTest = false;
    helperMaterial.transparent = true;
    helperMaterial.opacity = 0.35;
    scene.add(helper);

    rigs.push({ childBone });
}

createRig(-6.6, 'linear');
createRig(-2.2, 'rapid50');
createRig(2.2, 'rapid75');
createRig(6.6, 'rigid');

const bendSlider = /** @type {HTMLInputElement | null} */ (document.getElementById('bend-slider'));
if (bendSlider) {
    bendSlider.addEventListener('input', () => {
        const angle = THREE.MathUtils.degToRad(Number(bendSlider.value));
        for (const rig of rigs) {
            rig.childBone.rotation.z = angle;
        }
    });
}

function animate() {
    requestAnimationFrame(animate);
    renderer.render(scene, camera);
}

animate();
