import * as THREE from 'three/webgpu';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';

const MODEL_URL = '/models/three/Horse.glb';

const grid = document.getElementById('grid');
const statusLine = document.getElementById('status-line');

/** @type {Array<{mesh:THREE.Mesh, renderer:THREE.WebGPURenderer, scene:THREE.Scene, camera:THREE.PerspectiveCamera}>} */
const cells = [];

const clock = new THREE.Clock();

/** @param {THREE.WebGPURenderer} r */
async function initWebGPURenderer(r) {
    const initCapable = /** @type {{ init?: () => Promise<void> }} */ (r);
    if (typeof initCapable.init === 'function') {
        await initCapable.init();
    }
}

function setStatus(text, isError = false) {
    if (!statusLine) {
        return;
    }
    statusLine.textContent = text;
    statusLine.style.color = isError ? '#ffb4a8' : '#ffd8a6';
}

/** @param {THREE.Mesh} mesh @param {number} targetCount */
function buildNames(mesh, targetCount) {
    const names = Array(targetCount)
        .fill('')
        .map((_, i) => `target_${i}`);

    if (!mesh.morphTargetDictionary) {
        return names;
    }

    for (const [name, index] of Object.entries(mesh.morphTargetDictionary)) {
        if (Number.isInteger(index) && index >= 0 && index < targetCount) {
            names[index] = name;
        }
    }

    return names;
}

/** @param {THREE.Material|THREE.Material[]} material */
function cloneMaterial(material) {
    if (Array.isArray(material)) {
        return material.map((m) => m.clone());
    }
    return material.clone();
}

/** @param {THREE.BufferGeometry} geometry @param {THREE.Material|THREE.Material[]} baseMaterial @param {string} label @param {number} index */
async function addCell(geometry, baseMaterial, label, index) {
    if (!grid) {
        return;
    }

    const cell = document.createElement('div');
    cell.className = 'cell';

    const thumb = document.createElement('div');
    thumb.className = 'thumb';

    const caption = document.createElement('div');
    caption.className = 'caption';
    caption.textContent = `${String(index).padStart(2, '0')}: ${label}`;

    cell.appendChild(thumb);
    cell.appendChild(caption);
    grid.appendChild(cell);

    const scene = new THREE.Scene();
    scene.background = new THREE.Color(0x15181c);

    const camera = new THREE.PerspectiveCamera(42, 158 / 110, 0.1, 3000);
    camera.position.set(220, 120, 400);
    camera.lookAt(0, 155, 0);

    scene.add(new THREE.HemisphereLight(0xc7dcff, 0x2e2a26, 2.1));

    const key = new THREE.DirectionalLight(0xffffff, 1.7);
    key.position.set(1, 1.1, 0.8);
    scene.add(key);

    const fill = new THREE.DirectionalLight(0xffece0, 0.8);
    fill.position.set(-1, 0.5, -0.8);
    scene.add(fill);

    const mesh = new THREE.Mesh(geometry, cloneMaterial(baseMaterial));
    mesh.scale.set(1.5, 1.5, 1.5);
    scene.add(mesh);

    if (mesh.morphTargetInfluences) {
        mesh.morphTargetInfluences.fill(0);
        if (index > 0) {
            mesh.morphTargetInfluences[index - 1] = 1;
        }
    }

    const renderer = new THREE.WebGPURenderer({ antialias: true });
    renderer.setSize(158, 110);
    await initWebGPURenderer(renderer);
    thumb.appendChild(renderer.domElement);

    cells.push({ mesh, renderer, scene, camera });
}

function loadHorse() {
    const loader = new GLTFLoader();
    setStatus('Loading local Horse.glb target gallery...');

    loader.load(
        MODEL_URL,
        async (gltf) => {
            const mesh = gltf.scene.children[0];
            if (!mesh || !mesh.isMesh) {
                setStatus('Loaded file, but expected a mesh in scene.children[0].', true);
                return;
            }

            const targetCount = mesh.morphTargetInfluences ? mesh.morphTargetInfluences.length : 0;
            const names = buildNames(mesh, targetCount);

            await addCell(mesh.geometry, mesh.material, 'Base mesh', 0);
            for (let i = 0; i < targetCount; i++) {
                await addCell(mesh.geometry, mesh.material, names[i], i + 1);
            }

            setStatus(`Loaded base + ${targetCount} morph targets.`);
        },
        undefined,
        (error) => {
            console.error(error);
            setStatus('Failed to load local /_common/models/three/Horse.glb.', true);
        }
    );
}

function animate() {
    requestAnimationFrame(animate);

    const dt = clock.getDelta();
    for (const cell of cells) {
        if (!cell || !cell.renderer || !cell.scene || !cell.camera) {
            continue;
        }

        cell.mesh.rotation.y += dt * 0.35; // = -.6; 
        cell.renderer.render(cell.scene, cell.camera);
    }
}

loadHorse();
animate();
