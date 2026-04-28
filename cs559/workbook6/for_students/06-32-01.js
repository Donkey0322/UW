// @ts-check

import { GrWorld } from "CS559-Framework/GrWorld.js";
import * as SimpleObjects from "CS559-Framework/SimpleObjects.js";

import { MeshStandardNodeMaterial } from "three/webgpu";
import * as tsl from "three/tsl";

let mydiv = document.getElementById("div1");
let world = await GrWorld.new({ width: mydiv ? 600 : 800, where: mydiv });

const material = new MeshStandardNodeMaterial();

const uv = tsl.uv(0);
const t = tsl.time.mul(0.5);
const movingUV = uv.mul(8.0).add(t);

const noise = tsl.mx_noise_float(movingUV, 1, 0);

const waves = tsl
  .sin(uv.x.mul(25.0).add(t.mul(4.0)))
  .mul(0.5)
  .add(0.5);

const pattern = noise.mul(0.6).add(waves.mul(0.4));

const darkBlue = tsl.color("#102060");
const cyan = tsl.color("#00e5ff");
const pink = tsl.color("#ff4fd8");

const baseColor = tsl.mix(darkBlue, cyan, pattern);
const finalColor = tsl.mix(baseColor, pink, waves.mul(noise));

material.colorNode = finalColor;

material.emissiveNode = finalColor.mul(0.35);
material.roughnessNode = tsl.float(0.35);
material.metalnessNode = tsl.float(0.15);

world.add(new SimpleObjects.GrSphere({ x: -2, y: 1, material: material }));

world.add(
  new SimpleObjects.GrSquareSign({
    x: 2,
    y: 1,
    size: 1,
    material: material,
  }),
);

world.go();

// 2026 Workbook
