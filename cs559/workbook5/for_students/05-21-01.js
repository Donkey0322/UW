// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";

let parentOfCanvas = document.getElementById("div1");
let world = new GrWorld({
  where: parentOfCanvas,
  groundplanesize: 12,
});

function makeCanvasTexture(drawFn, size = 512) {
  const canvas = document.createElement("canvas");
  canvas.width = size;
  canvas.height = size;
  const ctx = canvas.getContext("2d");
  if (!ctx) throw new Error("Could not get 2D context");
  drawFn(ctx, size);
  const tex = new T.CanvasTexture(canvas);
  tex.wrapS = T.RepeatWrapping;
  tex.wrapT = T.RepeatWrapping;
  tex.repeat.set(1, 1);
  return tex;
}

function makeStripeBumpTexture(size = 512) {
  return makeCanvasTexture((ctx, s) => {
    const img = ctx.createImageData(s, s);
    const data = img.data;

    for (let y = 0; y < s; y++) {
      for (let x = 0; x < s; x++) {
        const u = x / s;
        const v = y / s;

        // height in [0,1]
        const h =
          0.5 +
          0.5 *
            Math.sin(
              2 * Math.PI * 10 * u + 0.8 * Math.sin(2 * Math.PI * 4 * v),
            );

        const g = Math.floor(h * 255);
        const i = (y * s + x) * 4;
        data[i] = g;
        data[i + 1] = g;
        data[i + 2] = g;
        data[i + 3] = 255;
      }
    }
    ctx.putImageData(img, 0, 0);
  }, size);
}

function makeStripeNormalTexture(size = 512) {
  return makeCanvasTexture((ctx, s) => {
    const img = ctx.createImageData(s, s);
    const data = img.data;

    function height(u, v) {
      return (
        0.35 *
        Math.sin(2 * Math.PI * 10 * u + 0.8 * Math.sin(2 * Math.PI * 4 * v))
      );
    }

    const eps = 1 / s;

    for (let y = 0; y < s; y++) {
      for (let x = 0; x < s; x++) {
        const u = x / s;
        const v = y / s;

        const hx = height(u + eps, v) - height(u - eps, v);
        const hy = height(u, v + eps) - height(u, v - eps);

        const n = new T.Vector3(-hx * 8, -hy * 8, 1).normalize();

        const r = Math.floor((n.x * 0.5 + 0.5) * 255);
        const g = Math.floor((n.y * 0.5 + 0.5) * 255);
        const b = Math.floor((n.z * 0.5 + 0.5) * 255);

        const i = (y * s + x) * 4;
        data[i] = r;
        data[i + 1] = g;
        data[i + 2] = b;
        data[i + 3] = 255;
      }
    }

    ctx.putImageData(img, 0, 0);
  }, size);
}

function makeBrickColorTexture(size = 512) {
  return makeCanvasTexture((ctx, s) => {
    // mortar background
    ctx.fillStyle = "#cfc7ba";
    ctx.fillRect(0, 0, s, s);

    const rows = 8;
    const brickH = s / rows;
    const brickW = s / 4;
    const mortar = 8;

    for (let r = 0; r < rows; r++) {
      const offset = r % 2 === 0 ? 0 : brickW / 2;

      for (let c = -1; c < 5; c++) {
        const x = c * brickW + offset + mortar / 2;
        const y = r * brickH + mortar / 2;
        const w = brickW - mortar;
        const h = brickH - mortar;

        const hueShift = (r * 17 + c * 13) % 20;
        ctx.fillStyle = `rgb(${150 + hueShift}, ${65 + hueShift / 3}, ${45})`;
        ctx.fillRect(x, y, w, h);

        // subtle highlight/shadow so color map and bump map feel coordinated
        ctx.fillStyle = "rgba(255,255,255,0.10)";
        ctx.fillRect(x + 3, y + 3, w - 6, 8);
        ctx.fillStyle = "rgba(0,0,0,0.12)";
        ctx.fillRect(x + 3, y + h - 10, w - 6, 7);
      }
    }
  }, size);
}

function makeBrickBumpTexture(size = 512) {
  return makeCanvasTexture((ctx, s) => {
    // mortar lower
    ctx.fillStyle = "rgb(70,70,70)";
    ctx.fillRect(0, 0, s, s);

    const rows = 8;
    const brickH = s / rows;
    const brickW = s / 4;
    const mortar = 8;

    for (let r = 0; r < rows; r++) {
      const offset = r % 2 === 0 ? 0 : brickW / 2;

      for (let c = -1; c < 5; c++) {
        const x = c * brickW + offset + mortar / 2;
        const y = r * brickH + mortar / 2;
        const w = brickW - mortar;
        const h = brickH - mortar;

        // brick higher
        ctx.fillStyle = "rgb(215,215,215)";
        ctx.fillRect(x, y, w, h);

        // center slightly puffed up
        const grad = ctx.createLinearGradient(x, y, x, y + h);
        grad.addColorStop(0, "rgba(255,255,255,0.18)");
        grad.addColorStop(0.5, "rgba(255,255,255,0.0)");
        grad.addColorStop(1, "rgba(0,0,0,0.15)");
        ctx.fillStyle = grad;
        ctx.fillRect(x, y, w, h);
      }
    }
  }, size);
}

class DisplayObject extends GrObject {
  /**
   * @param {string} name
   * @param {T.Mesh} mesh
   * @param {number} x
   */
  constructor(name, mesh, x) {
    const group = new T.Group();
    super(name, group);

    this.group = group;
    this.mesh = mesh;

    // pedestal
    const pedestal = new T.Mesh(
      new T.CylinderGeometry(0.9, 1.1, 0.45, 32),
      new T.MeshStandardMaterial({
        color: "#888888",
        roughness: 0.9,
        metalness: 0.1,
      }),
    );
    pedestal.position.y = 0.225;
    group.add(pedestal);

    mesh.position.y = 1.35;
    group.add(mesh);

    group.position.x = x;
  }

  stepWorld(delta) {
    this.mesh.rotation.y += delta * 0.001;
  }
}

class MovingLight extends GrObject {
  constructor() {
    const group = new T.Group();
    super("MovingLight", group);

    this.group = group;
    this.time = 0;

    const point = new T.PointLight("white", 25, 100);
    point.position.set(3, 4, 0);
    group.add(point);

    const glow = new T.Mesh(
      new T.SphereGeometry(0.12, 16, 16),
      new T.MeshBasicMaterial({ color: "white" }),
    );
    point.add(glow);

    this.light = point;
  }

  stepWorld(delta) {
    this.time += delta * 0.001;
    const r = 5;
    this.light.position.x = Math.cos(this.time) * r;
    this.light.position.z = Math.sin(this.time) * r;
    this.light.position.y = 3 + Math.sin(this.time * 2) * 0.8;
  }
}

const bumpTex = makeStripeBumpTexture(512);
const normalTex = makeStripeNormalTexture(512);
const brickColorTex = makeBrickColorTexture(512);
const brickBumpTex = makeBrickBumpTexture(512);

brickColorTex.colorSpace = T.SRGBColorSpace;

const bumpMat = new T.MeshStandardMaterial({
  color: "#dddddd",
  roughness: 0.35,
  metalness: 0.05,
  bumpMap: bumpTex,
  bumpScale: 0.18,
});

const bumpMesh = new T.Mesh(new T.SphereGeometry(0.75, 64, 32), bumpMat);

const normalMat = new T.MeshStandardMaterial({
  color: "#dddddd",
  roughness: 0.35,
  metalness: 0.05,
  normalMap: normalTex,
  normalScale: new T.Vector2(1.2, 1.2),
});

const normalMesh = new T.Mesh(new T.SphereGeometry(0.75, 64, 32), normalMat);

const brickMat = new T.MeshStandardMaterial({
  map: brickColorTex,
  bumpMap: brickBumpTex,
  bumpScale: 0.08,
  roughness: 0.8,
  metalness: 0.0,
});

const brickMesh = new T.Mesh(
  new T.BoxGeometry(1.5, 1.5, 1.5, 1, 1, 1),
  brickMat,
);

const ground = new T.Mesh(
  new T.BoxGeometry(12, 0.2, 12),
  new T.MeshStandardMaterial({
    color: "#4f5f4f",
    roughness: 1,
    metalness: 0,
  }),
);
ground.position.y = -0.1;
world.scene.add(ground);

const ambient = new T.AmbientLight("white", 0.35);
world.scene.add(ambient);

const dir1 = new T.DirectionalLight("#ffdddd", 2.2);
dir1.position.set(4, 6, 3);
world.scene.add(dir1);

const dir2 = new T.DirectionalLight("#dde6ff", 1.8);
dir2.position.set(-4, 3, -3);
world.scene.add(dir2);

world.add(new DisplayObject("BumpObject", bumpMesh, -3.5));
world.add(new DisplayObject("NormalObject", normalMesh, 0));
world.add(new DisplayObject("BrickObject", brickMesh, 3.5));
world.add(new MovingLight());

world.go();
