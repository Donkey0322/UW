// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";

let parentOfCanvas = document.getElementById("div1");
let world = new GrWorld({
  where: parentOfCanvas,
  groundplanesize: 10,
});

function makeFace(topColor, bottomColor, label = "") {
  const canvas = document.createElement("canvas");
  canvas.width = 512;
  canvas.height = 512;
  const ctx = canvas.getContext("2d");

  if (!ctx) return canvas;

  const grad = ctx.createLinearGradient(0, 0, 0, 512);
  grad.addColorStop(0, topColor);
  grad.addColorStop(0.58, topColor);
  grad.addColorStop(0.59, bottomColor);
  grad.addColorStop(1, bottomColor);
  ctx.fillStyle = grad;
  ctx.fillRect(0, 0, 512, 512);

  const sun = ctx.createRadialGradient(390, 120, 10, 390, 120, 90);
  sun.addColorStop(0, "rgba(255,255,220,0.95)");
  sun.addColorStop(0.35, "rgba(255,240,180,0.55)");
  sun.addColorStop(1, "rgba(255,240,180,0)");
  ctx.fillStyle = sun;
  ctx.beginPath();
  ctx.arc(390, 120, 90, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = "rgba(40,70,120,0.55)";
  ctx.beginPath();
  ctx.moveTo(0, 320);
  ctx.lineTo(80, 250);
  ctx.lineTo(150, 300);
  ctx.lineTo(240, 230);
  ctx.lineTo(340, 295);
  ctx.lineTo(430, 245);
  ctx.lineTo(512, 300);
  ctx.lineTo(512, 512);
  ctx.lineTo(0, 512);
  ctx.closePath();
  ctx.fill();

  if (label) {
    ctx.fillStyle = "rgba(255,255,255,0.18)";
    ctx.font = "bold 72px sans-serif";
    ctx.textAlign = "center";
    ctx.fillText(label, 256, 90);
  }

  return canvas;
}

function makeBumpTexture() {
  const canvas = document.createElement("canvas");
  canvas.width = 256;
  canvas.height = 256;
  const ctx = canvas.getContext("2d");

  if (!ctx) return new T.CanvasTexture(canvas);

  ctx.fillStyle = "#808080";
  ctx.fillRect(0, 0, 256, 256);

  for (let y = 0; y < 256; y += 16) {
    for (let x = 0; x < 256; x += 16) {
      const v = ((x + y) / 16) % 2 === 0 ? 150 : 105;
      ctx.fillStyle = `rgb(${v},${v},${v})`;
      ctx.fillRect(x, y, 16, 16);
    }
  }

  const tex = new T.CanvasTexture(canvas);
  tex.wrapS = T.RepeatWrapping;
  tex.wrapT = T.RepeatWrapping;
  tex.repeat.set(4, 2);
  return tex;
}

class ReflectiveObject extends GrObject {
  constructor() {
    const group = new T.Group();

    // pedestal
    const pedestal = new T.Mesh(
      new T.CylinderGeometry(0.9, 1.1, 0.6, 32),
      new T.MeshStandardMaterial({
        color: "#666666",
        roughness: 0.85,
        metalness: 0.2,
      }),
    );
    pedestal.position.y = 0.3;
    group.add(pedestal);

    // reflective sphere
    const bumpTex = makeBumpTexture();
    const sphereMat = new T.MeshStandardMaterial({
      color: "white",
      metalness: 1,
      roughness: 0.12,
      bumpMap: bumpTex,
      bumpScale: 0.05,
      envMapIntensity: 1.4,
    });

    const sphere = new T.Mesh(new T.SphereGeometry(0.85, 48, 24), sphereMat);
    sphere.position.y = 1.45;
    group.add(sphere);

    // extra ring so reflection is easier to notice
    const ring = new T.Mesh(
      new T.TorusKnotGeometry(0.32, 0.1, 100, 18),
      new T.MeshStandardMaterial({
        color: "#d9e6ff",
        metalness: 1,
        roughness: 0.2,
        envMapIntensity: 1.2,
      }),
    );
    ring.position.set(0, 1.45, 0);
    ring.rotation.x = Math.PI / 3;
    group.add(ring);

    super("ReflectiveObject", group);
  }
}

// make a procedural cubemap so you do not need external image files
const cube = new T.CubeTexture([
  makeFace("#87bfff", "#4a8f3a", "PX"),
  makeFace("#7fb7ff", "#4a8f3a", "NX"),
  makeFace("#bfe3ff", "#87bfff", "PY"),
  makeFace("#6ea8ff", "#4a8f3a", "NY"),
  makeFace("#8ac0ff", "#4a8f3a", "PZ"),
  makeFace("#75adff", "#4a8f3a", "NZ"),
]);
cube.needsUpdate = true;
cube.colorSpace = T.SRGBColorSpace;

// use the same map for background and reflection
world.scene.background = cube;
world.scene.environment = cube;

const ambient = new T.AmbientLight("white", 0.5);
world.scene.add(ambient);

const dir = new T.DirectionalLight("white", 1);
dir.position.set(3, 5, 2);
world.scene.add(dir);

const obj = new ReflectiveObject();
world.add(obj);

world.camera.position.set(3, 2.5, 6);
world.camera.lookAt(0, 1.2, 0);

world.go();

// 2026 Workbook
