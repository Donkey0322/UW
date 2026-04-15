// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";

const diceTexture = new T.TextureLoader().load("../images/dice_texture.png");
diceTexture.colorSpace = T.SRGBColorSpace;

const FACE_CELLS = {
  1: [1, 1],
  2: [0, 1],
  3: [1, 2],
  4: [1, 0],
  5: [2, 1],
  6: [2, 2],
};

function cellUV(col, row) {
  const cellW = 1 / 3;
  const cellH = 1 / 3;

  const u0 = col * cellW;
  const u1 = (col + 1) * cellW;
  const v1 = 1 - row * cellH;
  const v0 = 1 - (row + 1) * cellH;

  return { u0, u1, v0, v1 };
}

function pushFace(positions, normals, uvs, corners, normal, pipNumber) {
  let [a, b, c, d] = corners;
  const target = new T.Vector3(...normal);

  const ab = new T.Vector3(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
  const ac = new T.Vector3(c[0] - a[0], c[1] - a[1], c[2] - a[2]);
  const actual = new T.Vector3().crossVectors(ab, ac).normalize();

  if (actual.dot(target) < 0) {
    [a, b, c, d] = [a, d, c, b];
  }

  const [nx, ny, nz] = normal;
  const [col, row] = FACE_CELLS[pipNumber];
  const { u0, u1, v0, v1 } = cellUV(col, row);

  positions.push(...a, ...b, ...c, ...a, ...c, ...d);

  for (let i = 0; i < 6; i++) {
    normals.push(nx, ny, nz);
  }

  uvs.push(
    u0,
    v1,
    u1,
    v1,
    u1,
    v0,

    u0,
    v1,
    u1,
    v0,
    u0,
    v0,
  );
}

class Dice extends GrObject {
  constructor(params = {}) {
    const x = params.x ?? 0;
    const y = params.y ?? 0;
    const z = params.z ?? 0;
    const size = params.size ?? 1;

    const s = size / 2;

    const positions = [];
    const normals = [];
    const uvs = [];

    // Front (+Z) -> 2
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-s, s, s],
        [s, s, s],
        [s, -s, s],
        [-s, -s, s],
      ],
      [0, 0, 1],
      2,
    );

    // Back (-Z) -> 5
    pushFace(
      positions,
      normals,
      uvs,
      [
        [s, s, -s],
        [-s, s, -s],
        [-s, -s, -s],
        [s, -s, -s],
      ],
      [0, 0, -1],
      5,
    );

    // Right (+X) -> 3
    pushFace(
      positions,
      normals,
      uvs,
      [
        [s, s, -s],
        [s, s, s],
        [s, -s, s],
        [s, -s, -s],
      ],
      [1, 0, 0],
      3,
    );

    // Left (-X) -> 4
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-s, s, s],
        [-s, s, -s],
        [-s, -s, -s],
        [-s, -s, s],
      ],
      [-1, 0, 0],
      4,
    );

    // Top (+Y) -> 1
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-s, s, -s],
        [-s, s, s],
        [s, s, s],
        [s, s, -s],
      ],
      [0, 1, 0],
      1,
    );

    // Bottom (-Y) -> 6
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-s, -s, s],
        [-s, -s, -s],
        [s, -s, -s],
        [s, -s, s],
      ],
      [0, -1, 0],
      6,
    );

    const geometry = new T.BufferGeometry();
    geometry.setAttribute(
      "position",
      new T.BufferAttribute(new Float32Array(positions), 3),
    );
    geometry.setAttribute(
      "normal",
      new T.BufferAttribute(new Float32Array(normals), 3),
    );
    geometry.setAttribute(
      "uv",
      new T.BufferAttribute(new Float32Array(uvs), 2),
    );

    const material = new T.MeshStandardMaterial({
      color: "white",
      map: diceTexture,
      roughness: 0.6,
    });

    const mesh = new T.Mesh(geometry, material);

    const group = new T.Group();
    group.add(mesh);
    group.position.set(x, y + size / 2, z);

    super("Dice", group);
  }
}

let world = new GrWorld();

world.scene.add(new T.AmbientLight("white", 0.6));

const dir = new T.DirectionalLight("white", 1.0);
dir.position.set(5, 8, 4);
world.scene.add(dir);

const d1 = new Dice({ x: -1.2, z: 0, size: 1 });
const d2 = new Dice({ x: 1.2, z: 0, size: 1 });

d2.objects[0].rotateX(Math.PI / 2);

world.add(d1);
world.add(d2);

world.go();
