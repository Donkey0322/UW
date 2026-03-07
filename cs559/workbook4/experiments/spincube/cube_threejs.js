// This code was written using Gemini
import * as THREE from 'three';

const canvas = document.getElementById('threejsCanvas');

const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(45, canvas.clientWidth / canvas.clientHeight, 0.1, 100);
camera.position.z = 5;

const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);

// 1. MATCH COLOR SPACE: Force linear output so it doesn't soften the bright greens
renderer.outputColorSpace = THREE.LinearSRGBColorSpace;

// 2. MATCH GEOMETRY SIZE
const geometry = new THREE.BoxGeometry(2, 2, 2);

// 3. MATCH SHADER MATH: Use Lambert (pure diffuse) to match our GLSL dot-product
const material = new THREE.MeshLambertMaterial({ 
    color: 0x00ff00, 
    flatShading: true
});
const cube = new THREE.Mesh(geometry, material);
scene.add(cube);

// 4. MATCH LIGHT INTENSITY: Use Math.PI to match the legacy 1.0 multiplier strength
const directionalLight = new THREE.DirectionalLight(0xffffff, Math.PI);
directionalLight.position.set(0.85, 0.8, 0.75);
scene.add(directionalLight);

// Match the 0.3 ambient float from the shader, scaled by PI for physical units
const ambientLight = new THREE.AmbientLight(0xffffff, 0.3 * Math.PI);scene.add(ambientLight);

function animate(now) {
    requestAnimationFrame(animate);
    
    // Derive absolute rotation from the timestamp
    const cubeRotation = now * 0.0006;
    
    // 5. MATCH ROTATION ORDER: Force 'YXZ' so X rotates first, matching glMatrix
    cube.rotation.set(cubeRotation, cubeRotation * 0.7, 0, 'YXZ');
    renderer.render(scene, camera);
}
requestAnimationFrame(animate); // Kick off the loop
