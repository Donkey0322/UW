import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import * as SkeletonUtils from 'three/addons/utils/SkeletonUtils.js';

// Knee-focused smooth/rigid comparison demo implemented by GitHub Copilot (GPT-5.3-Codex), directed by course staff.

const MODEL_URL = '/models/three/Michelle.glb';

const viewport = document.getElementById('viewport');
const statusText = document.getElementById('status');
const playButton = document.getElementById('btn-play');
const pauseButton = document.getElementById('btn-pause');
const halfButton = document.getElementById('btn-half');
const fullButton = document.getElementById('btn-full');

if (!viewport) {
    throw new Error('Missing #viewport element for knee comparison demo.');
}

const clock = new THREE.Clock();

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x7aa6d9);

const camera = new THREE.PerspectiveCamera(50, 1, 0.01, 100);
camera.position.set(0, 0.88, 2.05);
camera.lookAt(0, 0.72, 0);

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setPixelRatio(window.devicePixelRatio);
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.LinearToneMapping;
renderer.toneMappingExposure = 1.12;
viewport.appendChild(renderer.domElement);

const controls = new OrbitControls(camera, renderer.domElement);
controls.target.set(0, 0.72, 0);
controls.enableDamping = true;
controls.enablePan = false;
controls.minDistance = 0.9;
controls.maxDistance = 3.2;
controls.minAzimuthAngle = -0.35;
controls.maxAzimuthAngle = 0.35;
controls.minPolarAngle = 0.8;
controls.maxPolarAngle = 1.35;
controls.update();

scene.add(new THREE.AmbientLight(0xc7d9ff, 0.95));

const key = new THREE.DirectionalLight(0xffffff, 1.9);
key.position.set(2.6, 3.1, 2.2);
scene.add(key);

const rim = new THREE.DirectionalLight(0xffd8aa, 0.95);
rim.position.set(-2.4, 2.0, -1.2);
scene.add(rim);

const fill = new THREE.HemisphereLight(0xc8dcff, 0x4f647d, 0.95);
scene.add(fill);

const ground = new THREE.Mesh(
    new THREE.CircleGeometry(4.5, 52),
    new THREE.MeshStandardMaterial({
        color: 0x9fb8d6,
        roughness: 0.88,
        metalness: 0.05
    })
);
ground.rotation.x = -Math.PI / 2;
ground.position.y = 0;
scene.add(ground);

let smoothMixer = null;
let rigidMixer = null;
let smoothAction = null;
let rigidAction = null;
let playbackRate = 0.5;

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

function convertMeshToRigidSkinning(skinnedMesh) {
    if (!skinnedMesh || !skinnedMesh.isSkinnedMesh) {
        return;
    }

    const sourceWeights = skinnedMesh.geometry.getAttribute('skinWeight');
    if (!sourceWeights) {
        return;
    }

    const geometryCopy = skinnedMesh.geometry.clone();
    const rigidWeights = sourceWeights.array.slice();

    for (let i = 0; i < sourceWeights.count; i++) {
        const base = i * 4;
        let bestOffset = 0;
        let bestWeight = rigidWeights[base];

        for (let j = 1; j < 4; j++) {
            const candidate = rigidWeights[base + j];
            if (candidate > bestWeight) {
                bestWeight = candidate;
                bestOffset = j;
            }
        }

        rigidWeights[base] = 0;
        rigidWeights[base + 1] = 0;
        rigidWeights[base + 2] = 0;
        rigidWeights[base + 3] = 0;
        rigidWeights[base + bestOffset] = 1;
    }

    geometryCopy.setAttribute('skinWeight', new THREE.Float32BufferAttribute(rigidWeights, 4));
    skinnedMesh.geometry = geometryCopy;
}

function rigidifyModel(root) {
    root.traverse((child) => {
        if (child.isSkinnedMesh) {
            convertMeshToRigidSkinning(child);
        }
    });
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
        const smoothModel = SkeletonUtils.clone(gltf.scene);
        const rigidModel = SkeletonUtils.clone(gltf.scene);

        smoothModel.traverse((child) => {
            if (child.isMesh) {
                child.castShadow = false;
                child.receiveShadow = false;
            }
        });

        rigidModel.traverse((child) => {
            if (child.isMesh) {
                child.castShadow = false;
                child.receiveShadow = false;
            }
        });

        rigidifyModel(rigidModel);

        smoothModel.position.set(-0.55, 0, 0);
        rigidModel.position.set(0.55, 0, 0);

        scene.add(smoothModel);
        scene.add(rigidModel);

        smoothMixer = new THREE.AnimationMixer(smoothModel);
        rigidMixer = new THREE.AnimationMixer(rigidModel);
        smoothMixer.timeScale = playbackRate;
        rigidMixer.timeScale = playbackRate;

        if (gltf.animations.length > 0) {
            smoothAction = smoothMixer.clipAction(gltf.animations[0]);
            rigidAction = rigidMixer.clipAction(gltf.animations[0]);
            smoothAction.play();
            rigidAction.play();
            setStatus(`Loaded smooth vs rigid knee comparison (${gltf.animations.length} animation clip${gltf.animations.length === 1 ? '' : 's'}).`);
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
        if (smoothAction) {
            smoothAction.paused = false;
        }
        if (rigidAction) {
            rigidAction.paused = false;
        }
        playButton.classList.add('active');
        pauseButton?.classList.remove('active');
    });
}

if (pauseButton) {
    pauseButton.addEventListener('click', () => {
        if (smoothAction) {
            smoothAction.paused = true;
        }
        if (rigidAction) {
            rigidAction.paused = true;
        }
        pauseButton.classList.add('active');
        playButton?.classList.remove('active');
    });
}

if (halfButton) {
    halfButton.addEventListener('click', () => {
        playbackRate = 0.5;
        if (smoothMixer) {
            smoothMixer.timeScale = playbackRate;
        }
        if (rigidMixer) {
            rigidMixer.timeScale = playbackRate;
        }
        toggleRateButtons();
    });
}

if (fullButton) {
    fullButton.addEventListener('click', () => {
        playbackRate = 1;
        if (smoothMixer) {
            smoothMixer.timeScale = playbackRate;
        }
        if (rigidMixer) {
            rigidMixer.timeScale = playbackRate;
        }
        toggleRateButtons();
    });
}

function animate() {
    requestAnimationFrame(animate);

    const dt = clock.getDelta();
    smoothMixer?.update(dt);
    rigidMixer?.update(dt);

    controls.update();
    renderer.render(scene, camera);
}

animate();
