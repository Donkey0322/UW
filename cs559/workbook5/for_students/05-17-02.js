// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";

const dominoTexture = new T.TextureLoader().load("../images/dice_texture.png");
dominoTexture.colorSpace = T.SRGBColorSpace;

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

function pushFace(positions, normals, uvs, corners, normal, uvRect) {
  let [a, b, c, d] = corners;
  const target = new T.Vector3(...normal);

  const ab = new T.Vector3(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
  const ac = new T.Vector3(c[0] - a[0], c[1] - a[1], c[2] - a[2]);
  const actual = new T.Vector3().crossVectors(ab, ac).normalize();

  if (actual.dot(target) < 0) {
    [a, b, c, d] = [a, d, c, b];
  }

  const [nx, ny, nz] = normal;
  const { u0, u1, v0, v1 } = uvRect;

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

function numberUV(n) {
  const [col, row] = FACE_CELLS[n];
  return cellUV(col, row);
}

class Domino extends GrObject {
  /**
   * @param {number} leftNum
   * @param {number} rightNum
   * @param {{x?:number,y?:number,z?:number,width?:number,height?:number,depth?:number}} params
   */
  constructor(leftNum = 6, rightNum = 6, params = {}) {
    const x = params.x ?? 0;
    const y = params.y ?? 0;
    const z = params.z ?? 0;

    const width = params.width ?? 2.0;
    const height = params.height ?? 0.3;
    const depth = params.depth ?? 1.0;

    const hx = width / 2;
    const hy = height / 2;
    const hz = depth / 2;

    const positions = [];
    const normals = [];
    const uvs = [];

    // top: split into left half and right half
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-hx, hy, -hz],
        [0, hy, -hz],
        [0, hy, hz],
        [-hx, hy, hz],
      ],
      [0, 1, 0],
      numberUV(leftNum),
    );

    pushFace(
      positions,
      normals,
      uvs,
      [
        [0, hy, -hz],
        [hx, hy, -hz],
        [hx, hy, hz],
        [0, hy, hz],
      ],
      [0, 1, 0],
      numberUV(rightNum),
    );

    // bottom
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-hx, -hy, hz],
        [hx, -hy, hz],
        [hx, -hy, -hz],
        [-hx, -hy, -hz],
      ],
      [0, -1, 0],
      { u0: 0, u1: 0, v0: 0, v1: 0 },
    );

    // front (+z)
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-hx, hy, hz],
        [hx, hy, hz],
        [hx, -hy, hz],
        [-hx, -hy, hz],
      ],
      [0, 0, 1],
      { u0: 0, u1: 0, v0: 0, v1: 0 },
    );

    // back (-z)
    pushFace(
      positions,
      normals,
      uvs,
      [
        [hx, hy, -hz],
        [-hx, hy, -hz],
        [-hx, -hy, -hz],
        [hx, -hy, -hz],
      ],
      [0, 0, -1],
      { u0: 0, u1: 0, v0: 0, v1: 0 },
    );

    // right (+x)
    pushFace(
      positions,
      normals,
      uvs,
      [
        [hx, hy, -hz],
        [hx, hy, hz],
        [hx, -hy, hz],
        [hx, -hy, -hz],
      ],
      [1, 0, 0],
      { u0: 0, u1: 0, v0: 0, v1: 0 },
    );

    // left (-x)
    pushFace(
      positions,
      normals,
      uvs,
      [
        [-hx, hy, hz],
        [-hx, hy, -hz],
        [-hx, -hy, -hz],
        [-hx, -hy, hz],
      ],
      [-1, 0, 0],
      { u0: 0, u1: 0, v0: 0, v1: 0 },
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
      map: dominoTexture,
      roughness: 0.65,
    });

    const mesh = new T.Mesh(geometry, material);
    mesh.castShadow = true;
    mesh.receiveShadow = true;

    const group = new T.Group();
    group.add(mesh);
    group.position.set(x, y + hy, z);

    super(`Domino-${leftNum}-${rightNum}`, group);
  }
}

let world = new GrWorld();

world.scene.add(new T.AmbientLight("white", 0.7));

const light = new T.DirectionalLight("white", 1.0);
light.position.set(5, 8, 4);
world.scene.add(light);

const d1 = new Domino(6, 6, { x: 0, z: 0 });
world.add(d1);

const d2 = new Domino(6, 5, { x: 2.5, z: 0.2 });
world.add(d2);

world.go();

// 2026 Workbook
