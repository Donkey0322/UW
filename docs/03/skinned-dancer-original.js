import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';

// Original smooth skinning demo implemented by GitHub Copilot (GPT-5.3-Codex), directed by course staff.

const MODEL_URL = '/models/three/Michelle.glb';

const viewport = document.getElementById('viewport');
const statusText = document.getElementById('status');
const playButton = document.getElementById('btn-play');
const pauseButton = document.getElementById('btn-pause');
const halfButton = document.getElementById('btn-half');
const fullButton = document.getElementById('btn-full');

if (!viewport) {
    throw new Error('Missing #viewport element for skinned dancer original demo.');
}

const clock = new THREE.Clock();

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x7aa6d9);

const camera = new THREE.PerspectiveCamera(50, 1, 0.01, 100);
camera.position.set(0.9, 1.35, 1.95);
camera.lookAt(0, 0.95, 0);

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setPixelRatio(window.devicePixelRatio);
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.LinearToneMapping;
renderer.toneMappingExposure = 1.12;
viewport.appendChild(renderer.domElement);

const controls = new OrbitControls(camera, renderer.domElement);
controls.target.set(0, 0.95, 0);
controls.enableDamping = true;
controls.enablePan = false;
controls.minDistance = 0.8;
controls.maxDistance = 3.6;
controls.update();

scene.add(new THREE.AmbientLight(0xc7d9ff, 0.95));

const key = new THREE.DirectionalLight(0xffffff, 1.8);
key.position.set(2.7, 3.2, 2.4);
scene.add(key);

const rim = new THREE.DirectionalLight(0xffd8aa, 0.95);
rim.position.set(-2.2, 2.4, -1.4);
scene.add(rim);

const fill = new THREE.HemisphereLight(0xc8dcff, 0x4f647d, 0.95);
scene.add(fill);

const ground = new THREE.Mesh(
    new THREE.CircleGeometry(5.5, 56),
    new THREE.MeshStandardMaterial({
        color: 0x9fb8d6,
        roughness: 0.88,
        metalness: 0.05
    })
);
ground.rotation.x = -Math.PI / 2;
ground.position.y = 0;
scene.add(ground);

let mixer = null;
let action = null;
let playbackRate = 1;

function setStatus(text, isError = false) {
    if (!statusText) {
        return;
    }

    statusText.textContent = text;
    statusText.style.color = isError ? '#fecaca' : '#334155';
}

function toggleRateButtons() {
    if (halfButton) {
        halfButton.classList.toggle('active', playbackRate === 0.5);
    }

    if (fullButton) {
        fullButton.classList.toggle('active', playbackRate === 1);
    }
}

function resize() {
    const width = viewport.clientWidth || 680;
    const height = viewport.clientHeight || 430;

    camera.aspect = width / height;
    camera.updateProjectionMatrix();
    renderer.setSize(width, height, false);
}

window.addEventListener('resize', resize);
resize();

const loader = new GLTFLoader();
loader.load(
    MODEL_URL,
    (gltf) => {
        const model = gltf.scene;
        model.traverse((child) => {
            if (child.isMesh) {
                child.castShadow = false;
                child.receiveShadow = false;
            }
        });

        scene.add(model);
        mixer = new THREE.AnimationMixer(model);

        if (gltf.animations.length > 0) {
            action = mixer.clipAction(gltf.animations[0]);
            action.play();
            setStatus(`Loaded smooth skinning model (${gltf.animations.length} animation clip${gltf.animations.length === 1 ? '' : 's'}).`);
        } else {
            setStatus('Loaded Michelle.glb, but no animations were found.', true);
        }
    },
    undefined,
    (error) => {
        console.error(error);
        setStatus('Failed to load /_common/models/three/Michelle.glb', true);
    }
);

if (playButton) {
    playButton.addEventListener('click', () => {
        if (action) {
            action.paused = false;
        }
        playButton.classList.add('active');
        pauseButton?.classList.remove('active');
    });
}

if (pauseButton) {
    pauseButton.addEventListener('click', () => {
        if (action) {
            action.paused = true;
        }
        pauseButton.classList.add('active');
        playButton?.classList.remove('active');
    });
}

if (halfButton) {
    halfButton.addEventListener('click', () => {
        playbackRate = 0.5;
        if (mixer) {
            mixer.timeScale = playbackRate;
        }
        toggleRateButtons();
    });
}

if (fullButton) {
    fullButton.addEventListener('click', () => {
        playbackRate = 1;
        if (mixer) {
            mixer.timeScale = playbackRate;
        }
        toggleRateButtons();
    });
}

function animate() {
    requestAnimationFrame(animate);

    const dt = clock.getDelta();
    mixer?.update(dt);

    controls.update();
    renderer.render(scene, camera);
}

animate();
