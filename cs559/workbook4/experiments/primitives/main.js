import * as THREE from 'three';

const container = document.getElementById('container');
const width = 650;
const height = 500;

const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(50, width / height, 0.1, 1000);
camera.position.z = 10;

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setSize(width, height);
renderer.setPixelRatio(window.devicePixelRatio);
container.appendChild(renderer.domElement);

const ambient = new THREE.AmbientLight(0xffffff, 0.4);
scene.add(ambient);

const directional = new THREE.DirectionalLight(0xffffff, 2);
directional.position.set(5, 10, 7.5);
scene.add(directional);

// Geometry data
//@@Snippet:catalog
const geoData = [
    { name: 'Box', geo: new THREE.BoxGeometry(1, 1, 1) },
    { name: 'Sphere', geo: new THREE.SphereGeometry(0.7, 32, 32) },
    { name: 'Cylinder', geo: new THREE.CylinderGeometry(0.5, 0.5, 1, 32) },
    { name: 'Cone', geo: new THREE.ConeGeometry(0.6, 1, 32) },
    { name: 'Torus', geo: new THREE.TorusGeometry(0.5, 0.2, 16, 100) },
    { name: 'Knot', geo: new THREE.TorusKnotGeometry(0.4, 0.15, 100, 16) },
    { name: 'Dodeca', geo: new THREE.DodecahedronGeometry(0.7) },
    { name: 'Icosa', geo: new THREE.IcosahedronGeometry(0.7) },
    { name: 'Octa', geo: new THREE.OctahedronGeometry(0.7) },
    { name: 'Capsule', geo: new THREE.CapsuleGeometry(0.4, 0.6, 4, 16) },
    { name: 'Ring', geo: new THREE.RingGeometry(0.3, 0.7, 32) },
    { name: 'Plane', geo: new THREE.PlaneGeometry(1, 1) }
];
//@@Snippet:end

const material = new THREE.MeshStandardMaterial({ 
    color: 0x00ffcc, 
    metalness: 0.3, 
    roughness: 0.4,
    side: THREE.DoubleSide
});

const objects = [];

// Layout constants
const cols = 4;
const spacingX = 2.5;
const spacingY = 2.5;

geoData.forEach((item, index) => {
    // Create Mesh
    const mesh = new THREE.Mesh(item.geo, material);
    const row = Math.floor(index / cols);
    const col = index % cols;
    mesh.position.x = (col - (cols - 1) / 2) * spacingX;
    mesh.position.y = (row - 1) * -spacingY;
    scene.add(mesh);

    // Create HTML Label
    const div = document.createElement('div');
    div.className = 'label';
    div.textContent = item.name;
    container.appendChild(div);

    objects.push({ mesh, label: div });
});

const tempVec = new THREE.Vector3();

function animate() {
    requestAnimationFrame(animate);
    const time = Date.now() * 0.001;

    objects.forEach((obj, i) => {
        // Rotate meshes
        obj.mesh.rotation.y = time + i;
        obj.mesh.rotation.x = time * 0.5;

        // Project 3D position to 2D screen space
        // We offset the label slightly below the mesh (y - 1.2)
        tempVec.copy(obj.mesh.position);
        tempVec.y -= 1.2; 
        tempVec.project(camera);

        // Convert normalized device coordinates to CSS pixels
        const x = (tempVec.x * 0.5 + 0.5) * width;
        const y = (tempVec.y * -0.5 + 0.5) * height;

        obj.label.style.left = `${x}px`;
        obj.label.style.top = `${y}px`;
    });

    renderer.render(scene, camera);
}

animate();