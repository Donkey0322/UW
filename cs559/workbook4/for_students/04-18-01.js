// @ts-check
// @ts-ignore
import * as T from "three";
// @ts-ignore
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
let renderer = new T.WebGLRenderer({ preserveDrawingBuffer: true });
renderer.setSize(500, 500);
const div1 = document.getElementById("div1");
if (!div1) {
    throw new Error("div1 not found");
}
div1.appendChild(renderer.domElement);
renderer.domElement.id = "canvas";
// Scene
const scene = new T.Scene();
scene.background = new T.Color(0xbfdff5);
// Camera
const camera = new T.PerspectiveCamera(45, 1, 0.1, 1000);
camera.position.set(8, 10, 20);
camera.lookAt(0, 3, 0);
// Controls
const controls = new OrbitControls(camera, renderer.domElement);
controls.target.set(0, 3, 0);
controls.update();
// Lights
const ambient = new T.AmbientLight(0xffffff, 0.5);
scene.add(ambient);
const dirLight = new T.DirectionalLight(0xffffff, 1.0);
dirLight.position.set(5, 10, 8);
scene.add(dirLight);
const pointLight = new T.PointLight(0xffffff, 0.8);
pointLight.position.set(-6, 8, 6);
scene.add(pointLight);
// Materials
const snowMat = new T.MeshStandardMaterial({
    color: 0xf5f5f5,
    roughness: 0.8,
    metalness: 0.0,
});
const groundMat = new T.MeshStandardMaterial({
    color: 0xd8d8d8,
    roughness: 1.0,
    metalness: 0.0,
});
const blackMat = new T.MeshPhongMaterial({
    color: 0x111111,
    shininess: 80,
});
const orangeMat = new T.MeshPhongMaterial({
    color: 0xff7f2a,
    shininess: 40,
});
const brownMat = new T.MeshStandardMaterial({
    color: 0x8b5a2b,
    roughness: 0.9,
    metalness: 0.0,
});
const redMat = new T.MeshPhongMaterial({
    color: 0xaa2222,
    shininess: 60,
});
// Ground
const ground = new T.Mesh(new T.BoxGeometry(14, 0.5, 14), groundMat);
ground.position.y = -0.25;
scene.add(ground);
// Snowman group
const snowman = new T.Group();
scene.add(snowman);
// Body
const bottom = new T.Mesh(new T.SphereGeometry(2, 32, 32), snowMat);
bottom.position.set(0, 2, 0);
snowman.add(bottom);
const middle = new T.Mesh(new T.SphereGeometry(1.5, 32, 32), snowMat);
middle.position.set(0, 4.7, 0);
snowman.add(middle);
const head = new T.Mesh(new T.SphereGeometry(1.1, 32, 32), snowMat);
head.position.set(0, 6.8, 0);
snowman.add(head);
// Eyes
const eyeGeo = new T.SphereGeometry(0.1, 16, 16);
const leftEye = new T.Mesh(eyeGeo, blackMat);
leftEye.position.set(-0.28, 7.0, 1.0);
snowman.add(leftEye);
const rightEye = new T.Mesh(eyeGeo, blackMat);
rightEye.position.set(0.28, 7.0, 1.0);
snowman.add(rightEye);
// Nose
const nose = new T.Mesh(new T.ConeGeometry(0.12, 0.8, 20), orangeMat);
nose.position.set(0, 6.75, 1.35);
nose.rotation.x = Math.PI / 2;
snowman.add(nose);
// Mouth
for (let i = 0; i < 5; i++) {
    const mouthDot = new T.Mesh(eyeGeo, blackMat);
    const x = -0.32 + i * 0.16;
    const y = 6.35 + Math.abs(i - 2) * 0.04;
    mouthDot.position.set(x, y, 1.02);
    snowman.add(mouthDot);
}
// Buttons
for (let i = 0; i < 3; i++) {
    const button = new T.Mesh(new T.SphereGeometry(0.12, 16, 16), blackMat);
    button.position.set(0, 4.1 + i * 0.55, 1.45);
    snowman.add(button);
}
// Arms
const armGeo = new T.CylinderGeometry(0.05, 0.05, 2.8, 12);
const leftArm = new T.Mesh(armGeo, brownMat);
leftArm.position.set(-2.1, 4.8, 0);
leftArm.rotation.z = -Math.PI / 3;
leftArm.rotation.x = 0.2;
snowman.add(leftArm);
const rightArm = new T.Mesh(armGeo, brownMat);
rightArm.position.set(2.1, 4.8, 0);
rightArm.rotation.z = Math.PI / 3;
rightArm.rotation.x = -0.2;
snowman.add(rightArm);
// Hat brim
const hatBrim = new T.Mesh(new T.CylinderGeometry(0.9, 0.9, 0.12, 24), redMat);
hatBrim.position.set(0, 7.75, 0);
snowman.add(hatBrim);
// Hat top
const hatTop = new T.Mesh(new T.CylinderGeometry(0.55, 0.55, 1.1, 24), blackMat);
hatTop.position.set(0, 8.3, 0);
snowman.add(hatTop);
/* Snowdog */
const snowdog = new T.Group();
scene.add(snowdog);
// Body
const dogBody = new T.Mesh(new T.SphereGeometry(1.2, 32, 32), snowMat);
dogBody.scale.set(1.5, 1, 1);
dogBody.position.set(5, 2, 0);
snowdog.add(dogBody);
// Head
const dogHead = new T.Mesh(new T.SphereGeometry(0.8, 32, 32), snowMat);
dogHead.position.set(6.8, 2.8, 0);
snowdog.add(dogHead);
// Nose
const dogNose = new T.Mesh(new T.SphereGeometry(0.15, 16, 16), blackMat);
dogNose.position.set(7.6, 2.8, 0);
snowdog.add(dogNose);
// Ears
const dogEar = new T.Mesh(new T.ConeGeometry(0.2, 0.6, 16), brownMat);
dogEar.position.set(6.5, 3.5, 0.3);
dogEar.rotation.z = 0.5;
snowdog.add(dogEar);
const dogEar2 = dogEar.clone();
dogEar2.position.z = -0.3;
snowdog.add(dogEar2);
// Legs
for (let i = 0; i < 4; i++) {
    const leg = new T.Mesh(new T.CylinderGeometry(0.15, 0.15, 1, 12), snowMat);
    const x = 4.5 + (i % 2) * 1.5;
    const z = i < 2 ? 0.5 : -0.5;
    leg.position.set(x, 1, z);
    snowdog.add(leg);
}
// Tail
const dogTail = new T.Mesh(new T.CylinderGeometry(0.1, 0.1, 1.2, 12), brownMat);
dogTail.position.set(3.5, 2.5, 0);
dogTail.rotation.z = -0.8;
snowdog.add(dogTail);
// Render loop
let t = 0;
function animate() {
    requestAnimationFrame(animate);
    t += 0.03;
    snowman.rotation.y = Math.sin(t) * 0.4;
    controls.update();
    renderer.render(scene, camera);
}
animate();
