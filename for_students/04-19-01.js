// @ts-check

import * as T from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
import { setupBasicScene } from "./04-19-01-helpers.js";

// students can use the object loader
// uncomment this if necessary
// import { OBJLoader } from "three/examples/jsm/loaders/OBJLoader.js";

/** Setup the window */
/** @type{number} */
let wid = 670; // window.innerWidth;
/** @type{number} */
let ht = 500; // window.innerHeight;
/** @type{T.WebGLRenderer} */
let renderer = new T.WebGLRenderer({ preserveDrawingBuffer: true });
renderer.setSize(wid, ht);
renderer.shadowMap.enabled = true;

document.getElementById("museum_area").appendChild(renderer.domElement);
renderer.domElement.id = "canvas";

/* setupBasicScene creates a scene and puts the pedestals in place */
/** @type{T.Scene} */
let scene = setupBasicScene();

// Here, we add a basic, simple first object to the museum.
/**@type{T.Material} */
let material1 = new T.MeshPhongMaterial({
  color: "#00aa00",
  shininess: 15,
  specular: "#00ff00",
});
/**@type{T.BufferGeometry} */
let geometry1 = new T.BoxGeometry(0.5, 0.5, 0.5);
/**@type{T.Mesh} */
let cube = new T.Mesh(geometry1, material1);
cube.position.set(2, 1.55, 2);
cube.rotation.set(Math.PI / 4, 0, Math.PI / 4);
cube.castShadow = true;
scene.add(cube);

const pendulumBaseY = 1.6;
const planetBaseY = 1.35;
const crystalBaseY = 1.5;

/* Pendulum */
let pendulum = new T.Group();
pendulum.position.set(-2, pendulumBaseY, 2);

let frameMat = new T.MeshStandardMaterial({
  color: "#7a8aa0",
  metalness: 0.5,
  roughness: 0.4,
});
let bobMat = new T.MeshPhongMaterial({
  color: "#ff5c00",
  shininess: 80,
  specular: "#ffd1dc",
});

/* top bar */
let topBar = new T.Mesh(new T.BoxGeometry(0.65, 0.1, 0.12), frameMat);
topBar.position.set(0, 0.42, 0);
topBar.castShadow = true;
pendulum.add(topBar);

/* swinging part */
let swinger = new T.Group();
swinger.position.set(0, 0.37, 0);
pendulum.add(swinger);

let rod = new T.Mesh(new T.CylinderGeometry(0.03, 0.03, 0.75, 16), frameMat);
rod.position.set(0, -0.38, 0);
rod.castShadow = true;
swinger.add(rod);

let bob = new T.Mesh(new T.SphereGeometry(0.16, 24, 24), bobMat);
bob.position.set(0, -0.78, 0);
bob.castShadow = true;
swinger.add(bob);

scene.add(pendulum);

/* Planet */
let planet = new T.Group();
planet.position.set(2, planetBaseY, -2);

let planetCoreMat = new T.MeshStandardMaterial({
  color: "#a66cff",
  metalness: 0.1,
  roughness: 0.7,
});
let ringMat = new T.MeshPhongMaterial({
  color: "#ffd166",
  shininess: 50,
  specular: "#fff2b3",
});

let planetCore = new T.Mesh(new T.SphereGeometry(0.32, 28, 28), planetCoreMat);
planetCore.castShadow = true;
planet.add(planetCore);

let ring = new T.Mesh(new T.TorusGeometry(0.5, 0.06, 16, 60), ringMat);
ring.rotation.x = Math.PI / 2.7;
ring.castShadow = true;
planet.add(ring);

scene.add(planet);

/* Crystal */
let crystal = new T.Group();
crystal.position.set(-2, crystalBaseY, -2);

let crystalMat = new T.MeshStandardMaterial({
  color: "#ff5c8a",
  metalness: 0.2,
  roughness: 0.35,
});
let baseRingMat = new T.MeshPhongMaterial({
  color: "#66ffee",
  shininess: 80,
  specular: "#ffffff",
});

let crystalCore = new T.Mesh(new T.OctahedronGeometry(0.35), crystalMat);
crystalCore.scale.set(0.8, 1.3, 0.8);
crystalCore.castShadow = true;
crystal.add(crystalCore);

let crystalRing = new T.Mesh(
  new T.TorusGeometry(0.28, 0.04, 16, 50),
  baseRingMat,
);
crystalRing.rotation.x = Math.PI / 2;
crystalRing.position.y = -0.18;
crystalRing.castShadow = true;
crystal.add(crystalRing);

scene.add(crystal);

/* Spotlights */
let spotlight_1 = new T.SpotLight(0xaaaaff);
let spotlight_2 = new T.SpotLight(0xaaaaff);
let spotlight_3 = new T.SpotLight(0xaaaaff);
let spotlight_4 = new T.SpotLight(0xaaaaff);

/**
 * @param {T.SpotLight} light
 * @param {number} x
 * @param {number} z
 * @param {T.Object3D} target
 */
function setupSpotlight(light, x, z, target) {
  light.position.set(x, 5, z);
  light.castShadow = true;
  light.target = target;

  light.angle = Math.PI / 16;
  light.intensity = 30;
  light.distance = 30;
  light.penumbra = 0.3;
  light.decay = 1;

  scene.add(light);
  scene.add(light.target);
}

setupSpotlight(spotlight_1, 2, 2, cube);
setupSpotlight(spotlight_2, -2, 2, pendulum);
setupSpotlight(spotlight_3, 2, -2, planet);
setupSpotlight(spotlight_4, -2, -2, crystal);

/* Cameras */
let main_camera = new T.PerspectiveCamera(60, wid / ht, 1, 100);
main_camera.position.set(0, 4, 6);
main_camera.rotation.set(-0.5, 0, 0);

/** this will be the "current camera" - we will switch when a button is pressed */
let active_camera = main_camera;

let camera_1 = new T.PerspectiveCamera(60, wid / ht, 1, 100);
camera_1.position.set(3.6, 2.4, 3.6);
camera_1.lookAt(2, 1.35, 2);

let camera_2 = new T.PerspectiveCamera(60, wid / ht, 1, 100);
camera_2.position.set(-3.6, 2.4, 3.6);
camera_2.lookAt(-2, 1.7, 2);

let camera_3 = new T.PerspectiveCamera(60, wid / ht, 1, 100);
camera_3.position.set(3.6, 2.4, -3.6);
camera_3.lookAt(2, 1.35, -2);

let camera_4 = new T.PerspectiveCamera(60, wid / ht, 1, 100);
camera_4.position.set(-3.6, 2.4, -3.6);
camera_4.lookAt(-2, 1.35, -2);

// add orbit controls - but only to the main camera
let controls = new OrbitControls(main_camera, renderer.domElement);

/** Tie the buttons to the cameras */
function setupCamButton(name, camera) {
  const button = document.getElementById(name);
  if (!(button instanceof HTMLButtonElement))
    throw new Error(`Button ${name} doesn't exist`);
  button.onclick = function () {
    active_camera = camera;
    renderer.render(scene, active_camera);
  };
}
setupCamButton("main_cam", main_camera);
setupCamButton("cam_1", camera_1);
setupCamButton("cam_2", camera_2);
setupCamButton("cam_3", camera_3);
setupCamButton("cam_4", camera_4);

renderer.render(scene, active_camera);

let lastTimestamp;

function animate(timestamp) {
  let timeDelta = 0.001 * (lastTimestamp ? timestamp - lastTimestamp : 0);
  lastTimestamp = timestamp;

  let t = timestamp * 0.001;

  cube.rotateOnWorldAxis(new T.Vector3(0, 1, 0), timeDelta);

  pendulum.position.y = pendulumBaseY + 0.05 * Math.sin(1.4 * t + 0.7);
  pendulum.rotation.y += 0.25 * timeDelta;
  swinger.rotation.z = 0.65 * Math.sin(2.2 * t);

  planet.position.y = planetBaseY + 0.1 * Math.sin(1.2 * t + 1.3);
  planet.rotation.y += 0.5 * timeDelta;
  ring.rotation.z += 1.2 * timeDelta;

  crystal.position.y = crystalBaseY + 0.07 * Math.sin(2.2 * t + 2.0);
  crystal.rotation.y += 1.0 * timeDelta;
  crystal.rotation.x = 0.15 * Math.sin(1.7 * t);
  crystalRing.rotation.z += 1.5 * timeDelta;

  controls.update(timeDelta);

  renderer.render(scene, active_camera);
  window.requestAnimationFrame(animate);
}
window.requestAnimationFrame(animate);

// 2026 Workbook
