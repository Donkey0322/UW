import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

// Setup common scene
const scene = new THREE.Scene();
scene.background = new THREE.Color(0xdddddd);

// Lighting
const dirLight = new THREE.DirectionalLight(0xffffff, 1);
dirLight.position.set(5, 10, 5);
scene.add(dirLight);
const ambient = new THREE.AmbientLight(0x404040, 2);
scene.add(ambient);

// Table (thin gray box)
const tableGeometry = new THREE.BoxGeometry(8, 0.2, 8);
const tableMaterial = new THREE.MeshPhongMaterial({ color: 0x888888 });
const table = new THREE.Mesh(tableGeometry, tableMaterial);
table.position.y = -0.1; // top is at y=0
scene.add(table);

// Objects on table
const boxGeo = new THREE.BoxGeometry(1, 1, 1);
const boxMat = new THREE.MeshPhongMaterial({ color: 0xff4444 });
const box = new THREE.Mesh(boxGeo, boxMat);
box.position.set(-1.5, 0.5, -1);
scene.add(box);

const torusGeo = new THREE.TorusGeometry(0.5, 0.2, 16, 32);
const torusMat = new THREE.MeshPhongMaterial({ color: 0x4444ff });
const torus = new THREE.Mesh(torusGeo, torusMat);
torus.position.set(1.5, 0.5, 1);
scene.add(torus);

const coneGeo = new THREE.ConeGeometry(0.5, 1.5, 16);
const coneMat = new THREE.MeshPhongMaterial({ color: 0x44ff44 });
const cone = new THREE.Mesh(coneGeo, coneMat);
cone.position.set(-1, 0.75, 1.5);
scene.add(cone);

const sphereObjGeo = new THREE.SphereGeometry(0.5, 32, 32);
const sphereObjMat = new THREE.MeshPhongMaterial({ color: 0xffff44 });
const sphereObj = new THREE.Mesh(sphereObjGeo, sphereObjMat);
sphereObj.position.set(1, 0.5, -1.5);
scene.add(sphereObj);

const cylObjGeo = new THREE.CylinderGeometry(0.4, 0.4, 1, 16);
const cylObjMat = new THREE.MeshPhongMaterial({ color: 0xff8800 });
const cylObj = new THREE.Mesh(cylObjGeo, cylObjMat);
cylObj.position.set(0, 0.5, 2);
scene.add(cylObj);

// Setup Camera 1 and its renderer (Orbit View)
const canvas1 = document.getElementById('canvas1');
const renderer1 = new THREE.WebGLRenderer({ canvas: canvas1, antialias: true });
renderer1.setSize(325, 325);
renderer1.setPixelRatio(window.devicePixelRatio);
const camera1 = new THREE.PerspectiveCamera(50, 1, 0.1, 100);
camera1.position.set(8, 6, 8);
camera1.lookAt(0, 0, 0);
const controls1 = new OrbitControls(camera1, canvas1);

// Setup Camera 2 and its renderer (LookAt View)
const canvas2 = document.getElementById('canvas2');
const renderer2 = new THREE.WebGLRenderer({ canvas: canvas2, antialias: true });
renderer2.setSize(325, 325);
renderer2.setPixelRatio(window.devicePixelRatio);
// Use OrthographicCamera instead of PerspectiveCamera
const aspect = 1; // 325 / 325
const frustumSize = 5;
const camera2 = new THREE.OrthographicCamera(
    frustumSize * aspect / -2.5,
    frustumSize * aspect / 2.5,
    frustumSize / 2.5,
    frustumSize / -2.5,
    .1,
    10
);

// Visualize Camera 2 in Scene 1
const cameraHelper = new THREE.CameraHelper(camera2);
scene.add(cameraHelper);

const sphereGeo = new THREE.SphereGeometry(0.15, 16, 16);
const matFrom = new THREE.MeshBasicMaterial({ color: 0x00aa00 }); // Look From
const matAt = new THREE.MeshBasicMaterial({ color: 0xaa00aa });   // Look At
const sphereFrom = new THREE.Mesh(sphereGeo, matFrom);
const sphereAt = new THREE.Mesh(sphereGeo, matAt);
scene.add(sphereFrom);
scene.add(sphereAt);

// Cylinder for V Up vector
// Orient cylinder along Z so lookAt works easily
const cylGeo = new THREE.CylinderGeometry(0.05, 0.05, 1, 16);
cylGeo.translate(0, 0.5, 0); // origin at base
cylGeo.rotateX(Math.PI / 2); // align with Z axis
const cylMat = new THREE.MeshBasicMaterial({ color: 0x00aaaa });
const cylUp = new THREE.Mesh(cylGeo, cylMat);
scene.add(cylUp);

// Get slider elements
const getVal = (id) => parseFloat(document.getElementById(id).value);

function updateCamera2() {
    const from = new THREE.Vector3(getVal('fromX'), getVal('fromY'), getVal('fromZ'));
    const at = new THREE.Vector3(getVal('atX'), getVal('atY'), getVal('atZ'));
    const up = new THREE.Vector3(getVal('upX'), getVal('upY'), getVal('upZ'));

    // Avoid zero length up vector
    if (up.lengthSq() < 0.001) {
        up.set(0, 1, 0);
    } else {
        up.normalize();
    }
    
    // Update Camera 2 transforms
    camera2.position.copy(from);
    camera2.up.copy(up);
    camera2.lookAt(at);
    camera2.updateProjectionMatrix();

    // Update helpers
    cameraHelper.update();
    sphereFrom.position.copy(from);
    sphereAt.position.copy(at);
    
    // Place V-up cylinder at Look At, pointing along V-up vector
    cylUp.position.copy(at);
    const upTarget = at.clone().add(up);
    cylUp.lookAt(upTarget);
    
    // Scale cylinder to a distinct length to indicate direction
    cylUp.scale.set(1, 1, 1.5);
}

// Map inputs to update function
const ids = ['fromX', 'fromY', 'fromZ', 'atX', 'atY', 'atZ', 'upX', 'upY', 'upZ'];
ids.forEach(id => {
    document.getElementById(id).addEventListener('input', updateCamera2);
});

// Initial update
updateCamera2();

// Animation loop
function animate() {
    requestAnimationFrame(animate);
    controls1.update();
    
    // Render view 1 (showing full scene and camera 2 visualization)
    renderer1.render(scene, camera1);
    
    // For view 2, hide camera helper and the look-from dot so camera doesn't see them
    cameraHelper.visible = false;
    sphereFrom.visible = false;
    
    renderer2.render(scene, camera2);
    
    // Restore for view 1 next frame
    cameraHelper.visible = true;
    sphereFrom.visible = true;
}
animate();
