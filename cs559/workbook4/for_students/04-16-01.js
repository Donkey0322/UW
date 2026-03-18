// @ts-check

import * as T from "three";

let renderer = new T.WebGLRenderer();
renderer.setSize(500, 500);
document.getElementById("div1").appendChild(renderer.domElement);

let scene = new T.Scene();

// make an array of materials
// student should improve these materials
let materials = [];

// Give each material some parameters to create different appearances
// Or try out other, more complex materials!
materials[0] = new T.MeshStandardMaterial({
  color: "red",
  roughness: 0.2,
  metalness: 0.1,
});
materials[1] = new T.MeshStandardMaterial({
  color: "blue",
  roughness: 0.8,
  metalness: 0.0,
});
materials[2] = new T.MeshStandardMaterial({
  color: "green",
  roughness: 0.4,
  metalness: 1.0,
});
materials[3] = new T.MeshPhongMaterial({
  color: "purple",
  shininess: 100,
  specular: "white",
});

materials[4] = new T.MeshPhongMaterial({
  color: "orange",
  shininess: 10,
  specular: "yellow",
});

materials[5] = new T.MeshLambertMaterial({
  color: "cyan",
});

materials[6] = new T.MeshToonMaterial({
  color: "pink",
});

materials[7] = new T.MeshPhysicalMaterial({
  color: "gold",
  roughness: 0.15,
  metalness: 1.0,
  clearcoat: 1.0,
  clearcoatRoughness: 0.1,
});

materials[8] = new T.MeshStandardMaterial({
  color: "brown",
  roughness: 1.0,
  metalness: 0.0,
  emissive: "#221100",
});

// make spheres to show off the materials
let geometry = new T.SphereGeometry(1, 20, 20);

// array of meshes
let spheres = [];
for (let i = 0; i < 9; i++) {
  spheres[i] = new T.Mesh(geometry, materials[i]);
  spheres[i].position.set(((i % 3) - 1) * 3, 0, Math.floor(i / 3) * 3);
  scene.add(spheres[i]);
}

// make some lights
let l1 = new T.DirectionalLight();
let l2 = new T.PointLight(0xffffff, 1, 0, 0); // white light, no decay
l2.position.set(10, 10, 10);
scene.add(l1);
scene.add(l2);

// a camera
let camera = new T.PerspectiveCamera();
camera.position.set(0, 10, 10);
camera.lookAt(0, -2, 0);

renderer.render(scene, camera);

// 2026 Workbook
