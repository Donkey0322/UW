import * as THREE from 'three/webgpu';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';

const MODEL_URL = '/models/three/Horse.glb';

const viewport = document.getElementById('viewport');
const slidersHost = document.getElementById('sliders');
const statusLine = document.getElementById('status-line');

const playButton = document.getElementById('btn-play');
const slowButton = document.getElementById('btn-slow');
const pauseButton = document.getElementById('btn-pause');
const resetButton = document.getElementById('btn-reset');

const MAIN_W = 420;
const MAIN_H = 360;

const clock = new THREE.Clock();

const mainScene = new THREE.Scene();
mainScene.background = new THREE.Color(0x15181c);

const mainCamera = new THREE.PerspectiveCamera(45, MAIN_W / MAIN_H, 0.1, 3000);
mainCamera.position.set(220, 160, 260);

const mainRenderer = new THREE.WebGPURenderer({ antialias: true });
mainRenderer.setSize(MAIN_W, MAIN_H);
if (viewport) {
    viewport.appendChild(mainRenderer.domElement);
}

/** @param {THREE.WebGPURenderer} r */
async function initWebGPURenderer(r) {
    const initCapable = /** @type {{ init?: () => Promise<void> }} */ (r);
    if (typeof initCapable.init === 'function') {
        await initCapable.init();
    }
}

const controls = new OrbitControls(mainCamera, mainRenderer.domElement);
controls.target.set(0, 90, 0);
controls.enableDamping = true;

const hemi = new THREE.HemisphereLight(0xc7dcff, 0x2e2a26, 2.2);
mainScene.add(hemi);

const key = new THREE.DirectionalLight(0xffffff, 1.8);
key.position.set(1, 1.1, 0.8);
mainScene.add(key);

const fill = new THREE.DirectionalLight(0xffece0, 0.9);
fill.position.set(-1, 0.5, -0.8);
mainScene.add(fill);

let horseMesh = null;
let mixer = null;
let action = null;
let playMode = 'regular';
let targetCount = 0;

/** @type {Array<{index:number,name:string,short:string,slider:HTMLInputElement,label:HTMLElement}>} */
let targetUI = [];

const speedScale = {
    regular: 1,
    slow: 0.2,
    manual: 0
};

function setStatus(text, isError = false) {
    if (!statusLine) {
        return;
    }
    statusLine.textContent = text;
    statusLine.style.color = isError ? '#ffb4a8' : '#ffd8a6';
}

function setPlayUI() {
    if (playButton) {
        playButton.classList.toggle('active', playMode === 'regular');
    }
    if (slowButton) {
        slowButton.classList.toggle('active', playMode === 'slow');
    }
    if (pauseButton) {
        pauseButton.classList.toggle('active', playMode === 'manual');
    }

    for (const item of targetUI) {
        item.slider.disabled = playMode !== 'manual';
    }
}

/** @param {string} name @param {number} index */
function shortLabel(name, index) {
    if (name.length >= 2) {
        return name.slice(-2);
    }
    return String(index).padStart(2, '0');
}

/** @param {THREE.Mesh} mesh */
function buildNameByIndex(mesh) {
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

function syncLabelsFromInfluences() {
    if (!horseMesh?.morphTargetInfluences) {
        return;
    }

    for (const item of targetUI) {
        const value = horseMesh.morphTargetInfluences[item.index] ?? 0;
        item.label.textContent = value.toFixed(2);
        item.slider.value = value.toString();
    }
}

function applyManualSlidersToMesh() {
    if (!horseMesh?.morphTargetInfluences) {
        return;
    }

    for (const item of targetUI) {
        horseMesh.morphTargetInfluences[item.index] = Number(item.slider.value);
        item.label.textContent = Number(item.slider.value).toFixed(2);
    }
}

function buildControls() {
    if (!horseMesh?.morphTargetInfluences || !slidersHost) {
        return;
    }

    slidersHost.innerHTML = '';
    targetUI = [];

    const names = buildNameByIndex(horseMesh);

    for (let i = 0; i < targetCount; i++) {
        const name = names[i];

        const row = document.createElement('div');
        row.className = 'slider-row';

        const token = document.createElement('span');
        token.className = 'slider-token';
        token.title = name;
        token.textContent = shortLabel(name, i);

        const labelValue = document.createElement('span');
        labelValue.className = 'slider-value';
        labelValue.textContent = '0.00';

        const slider = document.createElement('input');
        slider.type = 'range';
        slider.min = '0';
        slider.max = '1';
        slider.step = '0.01';
        slider.value = '0';
        slider.addEventListener('input', () => {
            if (playMode !== 'manual') {
                return;
            }
            applyManualSlidersToMesh();
        });

        row.appendChild(token);
        row.appendChild(slider);
        row.appendChild(labelValue);
        slidersHost.appendChild(row);

        targetUI.push({ index: i, name, short: token.textContent || '', slider, label: labelValue });
    }

    setPlayUI();
    syncLabelsFromInfluences();
}

function initButtons() {
    if (playButton) {
        playButton.addEventListener('click', () => {
            if (!horseMesh || !action) {
                return;
            }
            playMode = 'regular';
            action.paused = false;
            setPlayUI();
            setStatus('Regular playback. Sliders mirror animated morph weights.');
        });
    }

    if (slowButton) {
        slowButton.addEventListener('click', () => {
            if (!horseMesh || !action) {
                return;
            }
            playMode = 'slow';
            action.paused = false;
            setPlayUI();
            setStatus('Slow playback. Weight progression is easier to inspect.');
        });
    }

    if (pauseButton) {
        pauseButton.addEventListener('click', () => {
            if (!horseMesh || !action) {
                return;
            }
            playMode = 'manual';
            action.paused = true;
            setPlayUI();
            setStatus('Manual mode. Edit blend weights directly with sliders.');
        });
    }

    if (resetButton) {
        resetButton.addEventListener('click', () => {
            if (!action || !mixer) {
                return;
            }
            action.reset();
            mixer.setTime(0);
            if (playMode !== 'manual') {
                action.play();
                action.paused = false;
            }
            syncLabelsFromInfluences();
            setStatus('Animation time reset to start.');
        });
    }
}

function loadHorse() {
    const loader = new GLTFLoader();
    setStatus('Loading local Horse.glb model...');

    loader.load(
        MODEL_URL,
        (gltf) => {
            const object = gltf.scene.children[0];
            if (!object || !object.isMesh) {
                setStatus('Loaded file, but expected a mesh in scene.children[0].', true);
                return;
            }

            horseMesh = object;
            horseMesh.scale.set(1.5, 1.5, 1.5);
            mainScene.add(horseMesh);

            targetCount = horseMesh.morphTargetInfluences ? horseMesh.morphTargetInfluences.length : 0;

            if (targetCount === 0) {
                setStatus('The loaded horse mesh has no morph targets.', true);
                return;
            }

            mixer = new THREE.AnimationMixer(horseMesh);
            const clip = gltf.animations[0];
            if (clip) {
                action = mixer.clipAction(clip);
                action.setDuration(1);
                action.play();
            } else {
                playMode = 'manual';
                setStatus('No animation clip found. Manual slider mode only.', true);
            }

            buildControls();
            setStatus(`Loaded horse with ${targetCount} blendshapes.`);
        },
        undefined,
        (error) => {
            console.error(error);
            setStatus('Failed to load local /_common/models/three/Horse.glb.', true);
        }
    );
}

function renderLoop() {
    requestAnimationFrame(renderLoop);

    const dt = clock.getDelta();
    if (mixer && playMode !== 'manual') {
        mixer.update(dt * speedScale[playMode]);
        syncLabelsFromInfluences();
    }

    controls.update();

    mainRenderer.render(mainScene, mainCamera);
}

async function start() {
    await initWebGPURenderer(mainRenderer);
    initButtons();
    loadHorse();
    renderLoop();
}

start();
