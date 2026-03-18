/*jshint esversion: 6 */
// @ts-check

import * as T from "three";
import { OrbitControls } from "three/addons/controls/OrbitControls.js";

/* ========== renderer / scene / camera ========== */
const renderer = new T.WebGLRenderer({
  preserveDrawingBuffer: true,
  antialias: true,
});
renderer.setSize(600, 400);
document.body.appendChild(renderer.domElement);
renderer.domElement.id = "canvas";

const scene = new T.Scene();
scene.background = new T.Color(0xbfdcf0);

const camera = new T.PerspectiveCamera(
  40,
  renderer.domElement.width / renderer.domElement.height,
  1,
  1000,
);
camera.position.set(7, 5, 7);
camera.lookAt(0, 0, 0);

const controls = new OrbitControls(camera, renderer.domElement);
controls.target.set(0, 1, 0);
controls.update();

/* ========== lights ========== */
scene.add(new T.AmbientLight("white", 1));

const dirLight1 = new T.DirectionalLight(0xf0e0d0, 1.2);
dirLight1.position.set(3, 5, 2);
scene.add(dirLight1);

const dirLight2 = new T.DirectionalLight(0xd0e0f0, 0.9);
dirLight2.position.set(-3, 4, -2);
scene.add(dirLight2);

/* ========== ground ========== */
const groundMesh = new T.Mesh(
  new T.BoxGeometry(12, 0.1, 12),
  new T.MeshStandardMaterial({ color: 0x88b888, roughness: 0.9 }),
);
groundMesh.position.y = -0.05;
scene.add(groundMesh);

const grid = new T.GridHelper(12, 12, 0x446644, 0x88aa88);
grid.position.y = 0.001;
scene.add(grid);

/* ========== materials ========== */
const darkMat = new T.MeshStandardMaterial({ color: 0x222222 });
const darkerMat = new T.MeshStandardMaterial({ color: 0x111111 });
const skidMat = new T.MeshStandardMaterial({ color: 0x333333 });
const radarMat = new T.MeshStandardMaterial({
  color: 0xffffff,
  roughness: 0.4,
});
const radarStandMat = new T.MeshStandardMaterial({ color: 0xffff00 });

/* ========== functions ========== */
function makeBlade() {
  const shape = new T.Shape();
  shape.moveTo(0, 0);
  shape.bezierCurveTo(0.15, 0.08, 0.95, 0.12, 1.35, 0);
  shape.bezierCurveTo(0.95, -0.12, 0.15, -0.08, 0, 0);

  const geom = new T.ExtrudeGeometry(shape, {
    depth: 0.03,
    bevelEnabled: false,
  });
  geom.center();

  const mesh = new T.Mesh(
    geom,
    new T.MeshStandardMaterial({
      color: 0x1f1f1f,
      roughness: 0.35,
      metalness: 0.2,
    }),
  );

  mesh.rotation.x = Math.PI / 2;
  mesh.position.x = 0.78;
  return mesh;
}

function createRadar(position) {
  const radarBase = new T.Group();
  radarBase.position.copy(position);

  const radarStand = new T.Mesh(
    new T.CylinderGeometry(0.08, 0.12, 0.6, 16),
    radarStandMat,
  );
  radarStand.position.y = 0.3;
  radarBase.add(radarStand);

  const radarPivot = new T.Group();
  radarPivot.position.y = 0.6;
  radarBase.add(radarPivot);

  const dish = new T.Mesh(new T.ConeGeometry(0.28, 0.6, 20), radarMat);
  dish.rotation.x = -Math.PI / 2;
  dish.position.z = -0.3;
  radarPivot.add(dish);

  scene.add(radarBase);
  return { radarBase, radarPivot };
}

function createHelicopter() {
  const aircraft = new T.Group();

  const body = new T.Mesh(
    new T.CylinderGeometry(0.18, 0.28, 2.2, 24),
    new T.MeshStandardMaterial({ color: 0x3a6ea5, roughness: 0.5 }),
  );
  body.rotation.z = Math.PI / 2;
  aircraft.add(body);

  const nose = new T.Mesh(
    new T.SphereGeometry(0.22, 20, 20),
    new T.MeshStandardMaterial({ color: 0x7fbfdf, roughness: 0.4 }),
  );
  nose.scale.set(1.3, 1, 1);
  nose.position.x = 1.15;
  aircraft.add(nose);

  const tail = new T.Mesh(
    new T.BoxGeometry(0.9, 0.12, 0.12),
    new T.MeshStandardMaterial({ color: 0x2e4053 }),
  );
  tail.position.x = -1.25;
  aircraft.add(tail);

  const tailFin = new T.Mesh(
    new T.BoxGeometry(0.12, 0.45, 0.3),
    new T.MeshStandardMaterial({ color: 0x2e4053 }),
  );
  tailFin.position.set(-1.6, 0.22, 0);
  aircraft.add(tailFin);

  const skid1 = new T.Mesh(
    new T.CylinderGeometry(0.03, 0.03, 1.4, 12),
    skidMat,
  );
  skid1.rotation.z = Math.PI / 2;
  skid1.position.set(0, -0.45, 0.28);
  aircraft.add(skid1);

  const skid2 = new T.Mesh(
    new T.CylinderGeometry(0.03, 0.03, 1.4, 12),
    skidMat,
  );
  skid2.rotation.z = Math.PI / 2;
  skid2.position.set(0, -0.45, -0.28);
  aircraft.add(skid2);

  for (const x of [-0.5, 0.5]) {
    const leg1 = new T.Mesh(
      new T.CylinderGeometry(0.025, 0.025, 0.35, 12),
      skidMat,
    );
    leg1.position.set(x, -0.28, 0.28);
    aircraft.add(leg1);

    const leg2 = new T.Mesh(
      new T.CylinderGeometry(0.025, 0.025, 0.35, 12),
      skidMat,
    );
    leg2.position.set(x, -0.28, -0.28);
    aircraft.add(leg2);
  }

  const mast = new T.Mesh(
    new T.CylinderGeometry(0.04, 0.04, 0.35, 12),
    darkMat,
  );
  mast.position.y = 0.3;
  aircraft.add(mast);

  const rotorGroup = new T.Group();
  rotorGroup.position.y = 0.5;
  aircraft.add(rotorGroup);

  const hub = new T.Mesh(
    new T.CylinderGeometry(0.12, 0.12, 0.08, 20),
    darkerMat,
  );
  hub.rotation.x = Math.PI / 2;
  rotorGroup.add(hub);

  for (let i = 0; i < 4; i++) {
    const bladeHolder = new T.Group();
    bladeHolder.rotation.y = (i * Math.PI) / 2;
    bladeHolder.add(makeBlade());
    rotorGroup.add(bladeHolder);
  }

  scene.add(aircraft);
  return { aircraft, rotorGroup };
}

function createDrone() {
  const drone = new T.Group();
  const droneRotors = [];

  const droneBody = new T.Mesh(
    new T.BoxGeometry(0.6, 0.2, 0.6),
    new T.MeshStandardMaterial({ color: 0xffcc00 }),
  );
  drone.add(droneBody);

  const armMat = new T.MeshStandardMaterial({ color: 0x333333 });
  const armGeom = new T.BoxGeometry(1.2, 0.05, 0.1);

  const arm1 = new T.Mesh(armGeom, armMat);
  drone.add(arm1);

  const arm2 = new T.Mesh(armGeom, armMat);
  arm2.rotation.y = Math.PI / 2;
  drone.add(arm2);

  function makeRotor(x, z) {
    const rotor = new T.Group();
    rotor.position.set(x, 0.15, z);

    const hub = new T.Mesh(
      new T.CylinderGeometry(0.06, 0.06, 0.04, 12),
      darkerMat,
    );
    hub.rotation.x = Math.PI / 2;
    rotor.add(hub);

    const blade1 = new T.Mesh(new T.BoxGeometry(0.4, 0.02, 0.05), darkMat);
    rotor.add(blade1);

    const blade2 = blade1.clone();
    blade2.rotation.y = Math.PI / 2;
    rotor.add(blade2);

    drone.add(rotor);
    droneRotors.push(rotor);
  }

  makeRotor(0.5, 0.5);
  makeRotor(0.5, -0.5);
  makeRotor(-0.5, 0.5);
  makeRotor(-0.5, -0.5);

  scene.add(drone);
  return { drone, droneRotors };
}

/* ========== objects ========== */
const { aircraft, rotorGroup } = createHelicopter();
const { drone, droneRotors } = createDrone();

const radar1 = createRadar(new T.Vector3(0, 0, 0));

/* ========== animation ========== */

function updateHelicopter(t) {
  const radius = 3;
  const theta = t * 0.8;

  const x = radius * Math.cos(theta);
  const z = radius * Math.sin(theta);
  const y = 2 + 0.2 * Math.sin(2 * theta);

  aircraft.position.set(x, y, z);

  const dx = -radius * Math.sin(theta);
  const dz = radius * Math.cos(theta);
  const heading = Math.atan2(dz, dx);
  aircraft.rotation.y = -heading;

  rotorGroup.rotation.y = t * 18;
  radar1.radarPivot.lookAt(aircraft.position);
}

function updateDrone(t) {
  const radius = 2;
  const theta = t * 1.5;

  const x = radius * Math.cos(theta);
  const z = radius * Math.sin(theta);
  const y = 3 + 1 * Math.sin(theta * 2);

  drone.position.set(x, y, z);

  const dx = -radius * Math.sin(theta);
  const dz = radius * Math.cos(theta);
  const heading = Math.atan2(dz, dx);
  drone.rotation.y = -heading;

  droneRotors.forEach((rotor) => {
    rotor.rotation.y = t * 25;
  });
}

function animateLoop(timestamp) {
  const t = timestamp / 1000;

  updateHelicopter(t);
  updateDrone(t);

  controls.update();
  renderer.render(scene, camera);
  window.requestAnimationFrame(animateLoop);
}

window.requestAnimationFrame(animateLoop);
