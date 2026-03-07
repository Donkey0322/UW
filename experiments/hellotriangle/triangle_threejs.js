// This code was written using Gemini
import * as THREE from 'three';

const canvas = document.getElementById('threejsCanvas');

const scene = new THREE.Scene();

// Manually define the 3 vertices
const vertices = new Float32Array([
     0.0,  0.5, 0.0, // Top
    -0.5, -0.5, 0.0, // Bottom Left
     0.5, -0.5, 0.0  // Bottom Right
]);

const geometry = new THREE.BufferGeometry();
geometry.setAttribute('position', new THREE.BufferAttribute(vertices, 3));

// Basic material ignores lights
const material = new THREE.MeshBasicMaterial({ color: 0xffff00 });
const triangle = new THREE.Mesh(geometry, material);

scene.add(triangle);

// Force the camera bounds to [-1, 1] on all axes, ignoring aspect ratio, 
// to perfectly mimic the raw, stretched clip space of the GPU.
const camera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0.1, 10);
// Pull the camera back so the Z=0 triangle isn't clipped by the near plane!
camera.position.z = 1;

const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);

renderer.render(scene, camera);
