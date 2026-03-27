// In Class Activity 4: Three Practice
//
// Student: Yun-Chen Lee
// Student: ylee965
// AI Use Disclosure:
//

// @ts-check
import * as T from "three";

// get a canvas
let canvas = document.getElementById("myCanvas");
if (!(canvas instanceof HTMLCanvasElement))
  throw new Error("Canvas is not HTML Element");

// use the correct aspect ratio
const aspect = canvas.width / canvas.height;

// set up some three stuff...
let renderer = new T.WebGLRenderer({ canvas: canvas });
renderer.setSize(canvas.width, canvas.height);

let camera = new T.PerspectiveCamera(50, aspect, 0.1, 1000);
let scene = new T.Scene();
scene.background = new T.Color("lightblue");

// camera position
camera.position.set(4, 3, 8);
camera.lookAt(0, 1.5, 0);

// ===== lights =====
let mainLight = new T.DirectionalLight("white", 1.5);
mainLight.position.set(5, 8, 6);
scene.add(mainLight);

let ambient = new T.AmbientLight("white", 0.5);
scene.add(ambient);

// ===== materials =====
let snowMat = new T.MeshStandardMaterial({ color: "white" });
let blackMat = new T.MeshStandardMaterial({ color: "black" });
let orangeMat = new T.MeshStandardMaterial({ color: "orange" });
let brownMat = new T.MeshStandardMaterial({ color: "saddlebrown" });

// ===== ground =====
let ground = new T.Mesh(
  new T.BoxGeometry(10, 0.3, 10),
  new T.MeshStandardMaterial({ color: "skyblue" }),
);
ground.position.set(0, -0.8, 0);
scene.add(ground);

// ===== snowman body =====
let bottom = new T.Mesh(new T.SphereGeometry(1.2, 32, 32), snowMat);
bottom.position.set(0, 0, 0);
scene.add(bottom);

let middle = new T.Mesh(new T.SphereGeometry(0.85, 32, 32), snowMat);
middle.position.set(0, 1.45, 0);
scene.add(middle);

let head = new T.Mesh(new T.SphereGeometry(0.6, 32, 32), snowMat);
head.position.set(0, 2.55, 0);
scene.add(head);

// ===== eyes =====
let leftEye = new T.Mesh(new T.SphereGeometry(0.08, 16, 16), blackMat);
leftEye.position.set(-0.18, 2.65, 0.52);
scene.add(leftEye);

let rightEye = new T.Mesh(new T.SphereGeometry(0.08, 16, 16), blackMat);
rightEye.position.set(0.18, 2.65, 0.52);
scene.add(rightEye);

// ===== nose =====
let nose = new T.Mesh(new T.ConeGeometry(0.08, 0.45, 16), orangeMat);
nose.position.set(0, 2.48, 0.72);
nose.rotation.x = Math.PI / 2;
scene.add(nose);

// ===== buttons =====
let buttons = [
  new T.Mesh(new T.SphereGeometry(0.07, 16, 16), blackMat),
  new T.Mesh(new T.SphereGeometry(0.07, 16, 16), blackMat),
  new T.Mesh(new T.SphereGeometry(0.07, 16, 16), blackMat),
];
buttons.forEach((button, index) => {
  button.position.set(0, 1.4 + index * 0.3, 0.82);
  scene.add(button);
});

// ===== arms =====
let leftArm = new T.Mesh(new T.CylinderGeometry(0.05, 0.05, 1.6, 12), brownMat);
leftArm.position.set(-1.1, 1.55, 0);
leftArm.rotation.z = Math.PI / 3;
scene.add(leftArm);

let rightArm = new T.Mesh(
  new T.CylinderGeometry(0.05, 0.05, 1.6, 12),
  brownMat,
);
rightArm.position.set(1.1, 1.55, 0);
rightArm.rotation.z = -Math.PI / 3;
scene.add(rightArm);

// draw once
renderer.render(scene, camera);
