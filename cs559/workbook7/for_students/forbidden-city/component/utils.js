// @ts-check
//
// Forbidden City — Utilities
// ==========================
//
// Single canonical home for everything the component files share:
//
//   - Color palettes, materials, and procedural canvas textures.
//   - Geometry helpers (`box`, `cyl`, `cone`, `sphere`, `torus`).
//   - Roof / pillar / platform / stair primitives.
//   - Brick-wall builder (procedural fragment-shader masonry).
//   - Person / consort / cat / dog / bird makers.
//   - Tree / lantern / incense-burner / flower-field / cloud builders.
//   - Math helpers (`lerp`, `smoothstep`).
//
// External resources used: NONE.  All textures are generated procedurally
// from <canvas> drawing inside this file.  The brick wall does load an
// external GLSL pair (./brickWall.vs/.fs) via the framework helper.

import * as T from "three";
import { shaderMaterial } from "CS559-Framework/shaderHelper.js";

/* =========================================================================
 *  MATH HELPERS — generic easing / interpolation primitives shared by
 *  the creature, environment, and people component files.
 * ========================================================================= */

/** Linear interpolation a→b at parameter t (no clamp). */
export function lerp(a, b, t) {
  return a + (b - a) * t;
}

/** Smoothstep easing 0..1 → 0..1 with C¹ continuity at endpoints. */
export function smoothstep(t) {
  t = Math.max(0, Math.min(1, t));
  return t * t * (3 - 2 * t);
}

/* ========================================================================
 *  PROCEDURAL TEXTURES
 *    Built once and shared across materials. We avoid loading any image
 *    assets so the project has no external dependencies.
 * ====================================================================== */

/**
 * Build a brick-pattern CanvasTexture.
 * Each "brick" is roughly 64x16 px with a darker grout line between rows
 * and a half-brick offset on alternating rows so the wall reads like
 * proper running-bond masonry.
 */
function buildBrickTexture({
  base = "#9b1c1c",
  grout = "#3e0a0a",
  highlight = "#b22a2a",
  width = 256,
  height = 128,
} = {}) {
  const c = document.createElement("canvas");
  c.width = width;
  c.height = height;
  const ctx = c.getContext("2d");

  ctx.fillStyle = base;
  ctx.fillRect(0, 0, width, height);

  const brickH = 16;
  const brickW = 64;

  ctx.lineWidth = 2;
  ctx.strokeStyle = grout;

  for (let y = 0; y <= height; y += brickH) {
    ctx.beginPath();
    ctx.moveTo(0, y);
    ctx.lineTo(width, y);
    ctx.stroke();
  }

  for (let row = 0; row < height / brickH; row++) {
    const y = row * brickH;
    const xOffset = (row % 2) * (brickW / 2);
    for (let x = -brickW; x <= width + brickW; x += brickW) {
      ctx.beginPath();
      ctx.moveTo(x + xOffset, y);
      ctx.lineTo(x + xOffset, y + brickH);
      ctx.stroke();
    }
  }

  // Subtle texture variation so the wall doesn't look perfectly uniform.
  ctx.fillStyle = highlight;
  for (let i = 0; i < 60; i++) {
    const x = Math.random() * width;
    const y = Math.random() * height;
    ctx.fillRect(x, y, 8, 4);
  }

  const tex = new T.CanvasTexture(c);
  tex.wrapS = tex.wrapT = T.RepeatWrapping;
  tex.anisotropy = 4;
  return tex;
}

/**
 * Build a tile-roof CanvasTexture - parallel ridges from ridge to eave.
 */
function buildTileTexture({
  base = "#caa42a",
  shadow = "#7d650c",
  width = 256,
  height = 256,
} = {}) {
  const c = document.createElement("canvas");
  c.width = width;
  c.height = height;
  const ctx = c.getContext("2d");

  ctx.fillStyle = base;
  ctx.fillRect(0, 0, width, height);

  const tileW = 16;
  ctx.fillStyle = shadow;
  for (let x = 0; x < width; x += tileW) {
    ctx.fillRect(x, 0, 2, height);
    ctx.fillRect(x + tileW - 4, 0, 1, height);
  }

  const tileH = 32;
  ctx.fillStyle = "rgba(0,0,0,0.18)";
  for (let y = 0; y < height; y += tileH) {
    ctx.fillRect(0, y, width, 3);
  }

  const tex = new T.CanvasTexture(c);
  tex.wrapS = tex.wrapT = T.RepeatWrapping;
  tex.anisotropy = 4;
  return tex;
}

/** Stone street paving - grey slabs with grout lines. */
function buildStoneTexture() {
  const c = document.createElement("canvas");
  c.width = 256;
  c.height = 256;
  const ctx = c.getContext("2d");
  ctx.fillStyle = "#a89c84";
  ctx.fillRect(0, 0, 256, 256);
  ctx.strokeStyle = "#6b614e";
  ctx.lineWidth = 2;
  for (let y = 0; y <= 256; y += 32) {
    ctx.beginPath();
    ctx.moveTo(0, y);
    ctx.lineTo(256, y);
    ctx.stroke();
  }
  for (let x = 0; x <= 256; x += 64) {
    ctx.beginPath();
    ctx.moveTo(x, 0);
    ctx.lineTo(x, 256);
    ctx.stroke();
  }
  // alternating grout vertical seams
  ctx.beginPath();
  for (let y = 0; y < 256; y += 64) {
    ctx.moveTo(32, y);
    ctx.lineTo(32, y + 32);
  }
  ctx.stroke();
  // soft mottling
  for (let i = 0; i < 80; i++) {
    ctx.fillStyle = i % 2 ? "#94886e" : "#b3a78f";
    ctx.fillRect(Math.random() * 256, Math.random() * 256, 6, 4);
  }
  const tex = new T.CanvasTexture(c);
  tex.wrapS = tex.wrapT = T.RepeatWrapping;
  tex.anisotropy = 4;
  return tex;
}

const TEX = {
  brickRed: buildBrickTexture({
    base: "#a32424",
    grout: "#491111",
    highlight: "#b8332e",
  }),
  brickDeep: buildBrickTexture({
    base: "#7c1818",
    grout: "#330909",
    highlight: "#9c2222",
  }),
  tileYellow: buildTileTexture({ base: "#d8a026", shadow: "#7e5b13" }),
  tileGreen: buildTileTexture({ base: "#2c6c52", shadow: "#103a2c" }),
  tileDark: buildTileTexture({ base: "#1d4334", shadow: "#0a201a" }),
  stone: buildStoneTexture(),
};

/* ========================================================================
 *  MATERIALS
 * ====================================================================== */

export const MAT = {
  // Reds
  vermilion: new T.MeshStandardMaterial({ color: "#a32424", roughness: 0.6 }),
  cinnabar: new T.MeshStandardMaterial({ color: "#b32a1f", roughness: 0.55 }),
  deepRed: new T.MeshStandardMaterial({ color: "#6e1414", roughness: 0.78 }),
  wineRed: new T.MeshStandardMaterial({ color: "#4a0e0e", roughness: 0.85 }),

  // Brick walls (textured)
  brickRed: new T.MeshStandardMaterial({ map: TEX.brickRed, roughness: 0.85 }),
  brickDeep: new T.MeshStandardMaterial({ map: TEX.brickDeep, roughness: 0.9 }),

  // Tiled roofs (textured)
  tileYellow: new T.MeshStandardMaterial({
    map: TEX.tileYellow,
    roughness: 0.45,
  }),
  tileGreen: new T.MeshStandardMaterial({
    map: TEX.tileGreen,
    roughness: 0.55,
  }),
  tileDark: new T.MeshStandardMaterial({ map: TEX.tileDark, roughness: 0.6 }),

  // Stone (textured)
  stone: new T.MeshStandardMaterial({ map: TEX.stone, roughness: 0.88 }),

  // Metals
  gold: new T.MeshStandardMaterial({
    color: "#e1ae2a",
    metalness: 0.55,
    roughness: 0.32,
  }),
  brass: new T.MeshStandardMaterial({
    color: "#b58a2c",
    metalness: 0.7,
    roughness: 0.4,
  }),
  bronze: new T.MeshStandardMaterial({
    color: "#7e5828",
    metalness: 0.55,
    roughness: 0.5,
  }),
  copper: new T.MeshStandardMaterial({
    color: "#7a3920",
    metalness: 0.4,
    roughness: 0.55,
  }),

  // Tiles (solid for accents)
  glazedYellow: new T.MeshStandardMaterial({
    color: "#caa42a",
    roughness: 0.4,
    metalness: 0.18,
  }),
  glazedGreen: new T.MeshStandardMaterial({
    color: "#2c6c52",
    roughness: 0.45,
  }),
  glazedDark: new T.MeshStandardMaterial({ color: "#163a2c", roughness: 0.55 }),
  ridgeGold: new T.MeshStandardMaterial({
    color: "#e8b840",
    metalness: 0.6,
    roughness: 0.3,
  }),

  // Stone & wood
  whiteMarble: new T.MeshStandardMaterial({
    color: "#e9e2c8",
    roughness: 0.55,
  }),
  paleStone: new T.MeshStandardMaterial({ color: "#cdbfa0", roughness: 0.7 }),
  warmStone: new T.MeshStandardMaterial({ color: "#b39e7d", roughness: 0.85 }),
  greyStone: new T.MeshStandardMaterial({ color: "#7c7669", roughness: 0.85 }),
  darkWood: new T.MeshStandardMaterial({ color: "#3a1d12", roughness: 0.85 }),
  woodTrim: new T.MeshStandardMaterial({ color: "#5a2e1c", roughness: 0.75 }),

  // Nature & water
  jade: new T.MeshStandardMaterial({ color: "#3d8b72", roughness: 0.5 }),
  leaf: new T.MeshStandardMaterial({ color: "#3a6b3a", roughness: 0.85 }),
  pine: new T.MeshStandardMaterial({ color: "#274d2e", roughness: 0.9 }),
  earth: new T.MeshStandardMaterial({ color: "#5d4226", roughness: 1.0 }),
  water: new T.MeshStandardMaterial({
    color: "#2f6d8c",
    roughness: 0.18,
    metalness: 0.18,
    transparent: true,
    opacity: 0.78,
  }),
  cloud: new T.MeshStandardMaterial({ color: "#f5f4ee", roughness: 1.0 }),

  // Robe / consort / lantern colors
  black: new T.MeshStandardMaterial({ color: "#1b1b1b", roughness: 0.7 }),
  white: new T.MeshStandardMaterial({ color: "#f1eadb", roughness: 0.55 }),
  ivory: new T.MeshStandardMaterial({ color: "#ddd0a4", roughness: 0.6 }),
  skin: new T.MeshStandardMaterial({ color: "#e8c39d", roughness: 0.6 }),
  pink: new T.MeshStandardMaterial({ color: "#e788a8", roughness: 0.6 }),
  rose: new T.MeshStandardMaterial({ color: "#c24968", roughness: 0.55 }),
  purple: new T.MeshStandardMaterial({ color: "#6f3a90", roughness: 0.6 }),
  indigo: new T.MeshStandardMaterial({ color: "#243a7a", roughness: 0.6 }),
  blue: new T.MeshStandardMaterial({ color: "#3563a4", roughness: 0.6 }),
  teal: new T.MeshStandardMaterial({ color: "#2c7a86", roughness: 0.6 }),
  orange: new T.MeshStandardMaterial({ color: "#cc6624", roughness: 0.6 }),
  lemon: new T.MeshStandardMaterial({ color: "#e6c247", roughness: 0.55 }),
  emerald: new T.MeshStandardMaterial({ color: "#2e8b57", roughness: 0.55 }),

  // Glowing red lantern body
  lanternRed: new T.MeshStandardMaterial({
    color: "#bf2a25",
    emissive: "#9a1818",
    emissiveIntensity: 0.6,
    roughness: 0.4,
  }),
};

export const ROBE_COLORS = [
  MAT.indigo,
  MAT.blue,
  MAT.purple,
  MAT.rose,
  MAT.teal,
  MAT.emerald,
  MAT.orange,
  MAT.lemon,
  MAT.deepRed,
  MAT.jade,
];

export const CONSORT_COLORS = [
  MAT.pink,
  MAT.purple,
  MAT.rose,
  MAT.lemon,
  MAT.teal,
  MAT.emerald,
];

/* ========================================================================
 *  PRIMITIVE GEOMETRY HELPERS
 * ====================================================================== */

export function box(w, h, d, mat, x = 0, y = 0, z = 0) {
  const m = new T.Mesh(new T.BoxGeometry(w, h, d), mat);
  m.position.set(x, y, z);
  return m;
}

export function cyl(r, h, mat, x = 0, y = 0, z = 0, seg = 18, rTop) {
  const top = rTop === undefined ? r : rTop;
  const m = new T.Mesh(new T.CylinderGeometry(top, r, h, seg), mat);
  m.position.set(x, y, z);
  return m;
}

export function cone(r, h, mat, x = 0, y = 0, z = 0, seg = 14) {
  const m = new T.Mesh(new T.ConeGeometry(r, h, seg), mat);
  m.position.set(x, y, z);
  return m;
}

export function sphere(r, mat, x = 0, y = 0, z = 0, seg = 16) {
  const m = new T.Mesh(new T.SphereGeometry(r, seg, Math.max(8, seg / 2)), mat);
  m.position.set(x, y, z);
  return m;
}

export function torus(r, t, mat, x = 0, y = 0, z = 0) {
  const m = new T.Mesh(new T.TorusGeometry(r, t, 10, 24), mat);
  m.position.set(x, y, z);
  return m;
}

/* ========================================================================
 *  ROOFS - parametric Chinese hipped roof with curled eaves
 *          + tile-strip variant that adds visible parallel ridges
 * ====================================================================== */

/**
 * Parametric Chinese hipped roof with curled corners.
 * @param {number} width
 * @param {number} depth
 * @param {number} height
 * @param {T.Material} tileMat
 * @param {object} [opts]
 */
export function pavilionRoof(width, depth, height, tileMat, opts = {}) {
  const overhang = opts.overhang ?? 0.6;
  const curl = opts.curl ?? 0.55;
  const eaveDip = opts.eaveDip ?? 0.18;

  const W = width + overhang * 2;
  const D = depth + overhang * 2;
  const wSeg = 14;
  const dSeg = 10;

  const verts = [];
  const idx = [];
  const uvs = [];

  for (let j = 0; j <= dSeg; j++) {
    for (let i = 0; i <= wSeg; i++) {
      const u = i / wSeg;
      const v = j / dSeg;
      const x = (u - 0.5) * W;
      const z = (v - 0.5) * D;

      const dv = Math.abs(2 * v - 1);
      const ridgeT = Math.pow(1 - dv, 0.7);
      let y = height * ridgeT;

      const hu = Math.abs(2 * u - 1);
      const ridgeShortFall = Math.pow(hu, 1.6) * (1 - ridgeT) * height * 0.55;
      y -= ridgeShortFall;
      y -= eaveDip * height * Math.pow(dv, 4);

      const corner = Math.pow(dv, 4) * Math.pow(hu, 4);
      y += corner * curl * height * 1.3;

      verts.push(x, y, z);
      uvs.push(u * 4, v * 4);
    }
  }

  for (let j = 0; j < dSeg; j++) {
    for (let i = 0; i < wSeg; i++) {
      const a = j * (wSeg + 1) + i;
      const b = a + 1;
      const c = a + (wSeg + 1);
      const d = c + 1;
      idx.push(a, c, b, b, c, d);
    }
  }

  const g = new T.BufferGeometry();
  g.setAttribute("position", new T.Float32BufferAttribute(verts, 3));
  g.setAttribute("uv", new T.Float32BufferAttribute(uvs, 2));
  g.setIndex(idx);
  g.computeVertexNormals();
  return new T.Mesh(g, tileMat);
}

/**
 * Decorated roof: parametric pavilion roof + gold ridge bar + chiwen end
 * caps + eave fascia + a row of tile half-cylinders running ridge-to-eave
 * to make the roof read as glazed tile from a distance.
 */
export function tiledRoof(width, depth, height, tileMat, opts = {}) {
  const g = new T.Group();
  const roof = pavilionRoof(width, depth, height, tileMat, opts);
  g.add(roof);

  // Gold ridge bar
  const ridgeFrac = 0.55;
  const ridgeLen = width * ridgeFrac;
  const ridgeY = height + 0.04;
  g.add(box(ridgeLen, 0.18, 0.18, MAT.ridgeGold, 0, ridgeY, 0));

  // Chiwen (mythical) end caps
  for (const sign of [-1, 1]) {
    const cap = new T.Group();
    cap.add(box(0.32, 0.55, 0.34, MAT.gold, 0, 0.27, 0));
    cap.add(cone(0.13, 0.45, MAT.gold, 0, 0.65, 0, 6));
    cap.add(cone(0.08, 0.25, MAT.deepRed, 0, 0.55, 0.1, 6));
    cap.position.set((sign * ridgeLen) / 2, ridgeY - 0.05, 0);
    g.add(cap);
  }

  // Repeated tile ridge cylinders running ridge-to-eave (front and back).
  // We only place a few because the full set would push polygon counts up
  // unnecessarily; the diffuse texture supplies the rest of the look.
  const tileRidgeMat = MAT.gold;
  const tileCount = Math.max(6, Math.round(width * 1.6));
  for (let i = 0; i < tileCount; i++) {
    const x = -width / 2 + (i + 0.5) * (width / tileCount);
    // Front (z = depth/2) ridge
    const stripF = new T.Mesh(
      new T.CylinderGeometry(0.04, 0.04, depth + 1.2, 6),
      tileRidgeMat,
    );
    stripF.rotation.x = Math.PI / 2;
    stripF.rotation.z = Math.PI / 2;
    stripF.position.set(x, height * 0.05, 0);
    stripF.scale.x = 1.0;
    g.add(stripF);
  }

  // Eave fascia
  const W = width,
    D = depth;
  g.add(box(W + 1.4, 0.14, 0.18, MAT.gold, 0, 0.0, D / 2 + 0.55));
  g.add(box(W + 1.4, 0.14, 0.18, MAT.gold, 0, 0.0, -(D / 2 + 0.55)));
  g.add(box(0.18, 0.14, D + 1.4, MAT.gold, W / 2 + 0.55, 0.0, 0));
  g.add(box(0.18, 0.14, D + 1.4, MAT.gold, -(W / 2 + 0.55), 0.0, 0));

  // Eight roof "guardian beasts" (脊獸) along the ridge corners
  const beastCount = 5;
  for (const sx of [-1, 1]) {
    for (const sz of [-1, 1]) {
      for (let i = 0; i < beastCount; i++) {
        const u = (i + 1) / (beastCount + 1);
        const beast = sphere(
          0.07 - i * 0.005,
          MAT.gold,
          sx * (width * 0.5 - u * width * 0.4),
          0.05 + u * height * 0.6,
          sz * (depth * 0.5 - u * depth * 0.4),
          8,
        );
        g.add(beast);
      }
    }
  }

  return g;
}

/* ========================================================================
 *  WALLS, PLATFORMS, PILLARS
 * ====================================================================== */

/**
 * A brick wall panel with vertical seams plus alternating darker brick
 * lines via a procedural texture. Good for the city walls and palace
 * walls. Returns a single mesh.
 */
export function makeBrickWall({
  width = 10,
  height = 5,
  depth = 0.6,
  mat = MAT.brickRed,
  tileX = 1.0,
  tileY = 0.5,
  useShader = false,
  tint = "#ffffff",
} = {}) {
  if (useShader) {
    const shaderMat = makeBrickShaderMaterial({
      scaleX: width * tileX * 0.18,
      scaleY: height * tileY * 0.18,
      tint,
    });
    return new T.Mesh(new T.BoxGeometry(width, height, depth), shaderMat);
  }
  // Clone the material so we can tile the texture per-wall without
  // affecting other instances that share MAT.brickRed.
  const m = mat.clone();
  if (m.map) {
    m.map = m.map.clone();
    m.map.wrapS = m.map.wrapT = T.RepeatWrapping;
    m.map.repeat.set(width * tileX * 0.18, height * tileY * 0.18);
    m.map.needsUpdate = true;
  }
  const wall = new T.Mesh(new T.BoxGeometry(width, height, depth), m);
  return wall;
}

/* ========================================================================
 *  BRICK WALL SHADER MATERIAL  (procedural, lit, sunset-tinted)
 *
 *  Uses CS559-Framework's shaderMaterial helper to async-load
 *  ./brickWall.vs + ./brickWall.fs from the same folder.  Each instance
 *  gets its own uniforms object so per-wall tile scale and tint are
 *  independent.  All instances share a global `uTime` ticker that is
 *  advanced once per frame by `tickBrickShaders(seconds)`.
 * ====================================================================== */

const _brickShaderInstances = [];

/**
 * @param {{scaleX?:number, scaleY?:number, tint?:T.ColorRepresentation}} [opts]
 */
function makeBrickShaderMaterial({ scaleX = 1, scaleY = 1, tint } = {}) {
  const tintColor = new T.Color(tint || "#ffffff");
  const mat = shaderMaterial(
    "./forbidden-city/brickWall.vs",
    "./forbidden-city/brickWall.fs",
    {
      side: T.DoubleSide,
      uniforms: {
        uTime: { value: 0 },
        uScale: { value: new T.Vector2(scaleX, scaleY) },
        uTint: { value: tintColor },
        uLightDir: { value: new T.Vector3(-0.5, 0.85, -0.4).normalize() },
        uAmbient: { value: new T.Color(0.42, 0.34, 0.27) },
        uSunset: { value: new T.Color(1.0, 0.55, 0.3) },
      },
    },
  );
  _brickShaderInstances.push(mat);
  return mat;
}

/** Advance every brick-shader instance's uTime uniform.  Called once
 *  per frame from a tiny GrObject in the main scene file.            */
export function tickBrickShaders(seconds) {
  for (const mat of _brickShaderInstances) {
    if (mat && mat.uniforms && mat.uniforms.uTime) {
      mat.uniforms.uTime.value = seconds;
    }
  }
}

/**
 * A long stone-paved street segment.
 * Direction is the "long axis" (length).
 */
export function makeStoneStreet({
  length = 20,
  width = 4,
  mat = MAT.stone,
  axis = "z",
} = {}) {
  const m = mat.clone();
  if (m.map) {
    m.map = m.map.clone();
    m.map.wrapS = m.map.wrapT = T.RepeatWrapping;
    if (axis === "z") {
      m.map.repeat.set(width * 0.25, length * 0.25);
    } else {
      m.map.repeat.set(length * 0.25, width * 0.25);
    }
    m.map.needsUpdate = true;
  }
  const w = axis === "z" ? width : length;
  const d = axis === "z" ? length : width;
  const slab = new T.Mesh(new T.BoxGeometry(w, 0.12, d), m);
  return slab;
}

/** Lacquered round pillar with stone drum base + dougong brackets. */
export function pillar(h, colMat = MAT.cinnabar) {
  const g = new T.Group();
  g.add(cyl(0.22, 0.16, MAT.greyStone, 0, 0.08, 0, 16));
  g.add(cyl(0.18, 0.06, MAT.whiteMarble, 0, 0.18, 0, 16));
  g.add(cyl(0.16, h, colMat, 0, 0.21 + h / 2, 0, 16));
  g.add(box(0.46, 0.12, 0.46, MAT.gold, 0, 0.21 + h - 0.06, 0));
  g.add(box(0.6, 0.1, 0.32, MAT.gold, 0, 0.21 + h + 0.05, 0));
  g.add(box(0.32, 0.1, 0.6, MAT.gold, 0, 0.21 + h + 0.05, 0));
  return g;
}

/** Marble balustrade of given length. */
export function balustrade(length, height = 0.7) {
  const g = new T.Group();
  g.add(box(length, 0.08, 0.1, MAT.whiteMarble, 0, height, 0));
  g.add(box(length, 0.06, 0.1, MAT.whiteMarble, 0, 0.18, 0));
  const postCount = Math.max(2, Math.round(length / 0.9));
  for (let i = 0; i <= postCount; i++) {
    const x = -length / 2 + (i / postCount) * length;
    g.add(
      box(0.1, height + 0.18, 0.14, MAT.whiteMarble, x, (height + 0.18) / 2, 0),
    );
    g.add(sphere(0.07, MAT.whiteMarble, x, height + 0.22, 0, 10));
  }
  for (let i = 0; i < postCount; i++) {
    const xc = -length / 2 + ((i + 0.5) / postCount) * length;
    g.add(
      box(
        (length / postCount) * 0.7,
        0.06,
        0.05,
        MAT.whiteMarble,
        xc,
        height - 0.18,
        0,
      ),
    );
  }
  return g;
}

/** Tiered marble platform. */
export function marblePlatform(w, d, tiers = 3) {
  const g = new T.Group();
  const layerH = 0.45;
  for (let i = 0; i < tiers; i++) {
    const shrink = i * 0.7;
    g.add(
      box(
        w - shrink,
        layerH,
        d - shrink,
        MAT.whiteMarble,
        0,
        i * layerH + layerH / 2,
        0,
      ),
    );
    g.add(
      box(
        w - shrink,
        0.07,
        d - shrink,
        MAT.paleStone,
        0,
        i * layerH + layerH,
        0,
      ),
    );
  }
  return g;
}

/** Carved stair panel + steps (御路). */
export function dragonStairs(w, riseTotal) {
  const g = new T.Group();
  const stepCount = 6;
  const stepH = riseTotal / stepCount;
  const stepD = 0.45;
  for (let i = 0; i < stepCount; i++) {
    const y = i * stepH + stepH / 2;
    const z = -i * stepD;
    g.add(box(w, stepH, stepD, MAT.whiteMarble, 0, y, z));
  }
  const slab = new T.Mesh(
    new T.BoxGeometry(w * 0.4, 0.12, stepCount * stepD),
    MAT.paleStone,
  );
  slab.rotation.x = -Math.atan2(riseTotal, stepCount * stepD);
  slab.position.set(0, riseTotal / 2 + 0.05, -(stepCount * stepD) / 2 + 0.1);
  g.add(slab);
  for (let i = 0; i < 6; i++) {
    const t = i / 5;
    const wisp = new T.Mesh(
      new T.TorusGeometry(0.18, 0.04, 8, 14, Math.PI),
      MAT.gold,
    );
    wisp.position.set(
      0,
      riseTotal * (0.95 - t) + 0.15,
      -t * stepCount * stepD + 0.1,
    );
    wisp.rotation.x = Math.PI / 2 + 0.3;
    wisp.rotation.y = (t - 0.5) * 1.4;
    g.add(wisp);
  }
  return g;
}

/* ========================================================================
 *  PERSON BUILDER
 *    Returns separate pivots for torso / head / left+right legs so
 *    callers can do walking, bowing, head-turning independently.
 * ====================================================================== */

/**
 * @param {object} cfg
 * @param {T.Material} [cfg.robe]
 * @param {T.Material} [cfg.hat]
 * @param {T.Material} [cfg.belt]
 * @param {number}     [cfg.scale=1]
 * @param {boolean}    [cfg.withLegs=false]  segmented legs for walkers
 * @returns {{
 *   group:T.Group, torso:T.Group, head:T.Group,
 *   legL?:T.Group, legR?:T.Group
 * }}
 */
export function makePerson(cfg = {}) {
  const robe = cfg.robe || MAT.deepRed;
  const hat = cfg.hat || MAT.black;
  const belt = cfg.belt || MAT.gold;
  const withLegs = cfg.withLegs ?? false;

  const group = new T.Group();

  /** @type {T.Group | undefined} */
  let legLPivot;
  /** @type {T.Group | undefined} */
  let legRPivot;

  if (!withLegs) {
    // Lower robe (skirt) - stays put
    const skirt = new T.Mesh(new T.CylinderGeometry(0.24, 0.3, 0.6, 16), robe);
    skirt.position.y = 0.3;
    group.add(skirt);
  } else {
    // Visible legs that can swing
    legLPivot = new T.Group();
    legLPivot.position.set(-0.1, 0.55, 0);
    const calfL = new T.Mesh(
      new T.CylinderGeometry(0.07, 0.07, 0.55, 8),
      MAT.darkWood,
    );
    calfL.position.y = -0.275;
    legLPivot.add(calfL);
    legLPivot.add(box(0.18, 0.06, 0.22, MAT.black, 0, -0.59, 0.05));
    group.add(legLPivot);

    legRPivot = new T.Group();
    legRPivot.position.set(0.1, 0.55, 0);
    const calfR = calfL.clone();
    legRPivot.add(calfR);
    legRPivot.add(box(0.18, 0.06, 0.22, MAT.black, 0, -0.59, 0.05));
    group.add(legRPivot);

    // Short skirt (above the knees)
    const shortSkirt = new T.Mesh(
      new T.CylinderGeometry(0.18, 0.22, 0.25, 12),
      robe,
    );
    shortSkirt.position.y = 0.55;
    group.add(shortSkirt);
  }

  const torso = new T.Group();
  torso.position.set(0, 0.6, 0);
  group.add(torso);

  const trunk = new T.Mesh(new T.CylinderGeometry(0.22, 0.24, 0.45, 14), robe);
  trunk.position.y = 0.225;
  torso.add(trunk);

  const beltMesh = new T.Mesh(new T.TorusGeometry(0.245, 0.04, 8, 16), belt);
  beltMesh.rotation.x = Math.PI / 2;
  beltMesh.position.y = 0.05;
  torso.add(beltMesh);

  const sleeveL = new T.Mesh(new T.CylinderGeometry(0.08, 0.1, 0.4, 10), robe);
  sleeveL.position.set(-0.27, 0.18, 0);
  sleeveL.rotation.z = 0.4;
  torso.add(sleeveL);
  const sleeveR = sleeveL.clone();
  sleeveR.position.x = 0.27;
  sleeveR.rotation.z = -0.4;
  torso.add(sleeveR);

  const head = new T.Group();
  head.position.set(0, 0.5, 0);
  torso.add(head);
  head.add(new T.Mesh(new T.SphereGeometry(0.16, 14, 10), MAT.skin));

  const hatBrim = new T.Mesh(new T.CylinderGeometry(0.22, 0.22, 0.04, 16), hat);
  hatBrim.position.y = 0.11;
  head.add(hatBrim);
  const hatTop = new T.Mesh(new T.CylinderGeometry(0.13, 0.16, 0.18, 16), hat);
  hatTop.position.y = 0.22;
  head.add(hatTop);
  head.add(sphere(0.05, MAT.gold, 0, 0.34, 0, 10));

  group.scale.setScalar(cfg.scale ?? 1);

  return {
    group,
    torso,
    head,
    legL: legLPivot,
    legR: legRPivot,
  };
}

/* ========================================================================
 *  CONSORT BUILDER  (palace ladies / 妃嬪)
 *
 *  More detail than makePerson: layered robes, wider sleeves, sash, hair
 *  bun + headpiece, and small simple eyes/mouth on the face.  Returns
 *  pivots for animation:  group, head, armL/armR, body, sash.
 * ====================================================================== */

/**
 * @param {object} cfg
 * @param {T.Material} [cfg.outer]   outer robe color
 * @param {T.Material} [cfg.inner]   inner robe + sleeves
 * @param {T.Material} [cfg.sash]    sash band material
 * @param {T.Material} [cfg.hair]    hair material (default near-black)
 * @param {number}     [cfg.scale=1]
 * @returns {{
 *   group:T.Group, body:T.Group, head:T.Group,
 *   armL:T.Group, armR:T.Group,
 *   handL:T.Group, handR:T.Group,
 *   sashMesh:T.Mesh
 * }}
 */
export function makeConsort(cfg = {}) {
  const outer = cfg.outer || MAT.cinnabar;
  const inner = cfg.inner || MAT.lemon;
  const sashMat = cfg.sash || MAT.gold;
  const hairMat = cfg.hair || MAT.black;
  const scale = cfg.scale ?? 1;

  const group = new T.Group();

  // --- LOWER BODY (long flared skirt / 裙) -------------------------------
  const skirt = new T.Mesh(new T.CylinderGeometry(0.22, 0.36, 0.85, 16), outer);
  skirt.position.y = 0.42;
  group.add(skirt);
  // Inner-robe peeks at hem
  const hem = new T.Mesh(new T.CylinderGeometry(0.36, 0.4, 0.1, 16), inner);
  hem.position.y = 0.05;
  group.add(hem);

  // --- BODY (torso with outer + inner robe layered) ----------------------
  const body = new T.Group();
  body.position.y = 0.86;
  group.add(body);

  const torsoOuter = new T.Mesh(
    new T.CylinderGeometry(0.24, 0.27, 0.55, 14),
    outer,
  );
  torsoOuter.position.y = 0.05;
  body.add(torsoOuter);
  // V-neck inner robe peeking out at the chest
  const collar = new T.Mesh(
    new T.CylinderGeometry(0.21, 0.22, 0.32, 12),
    inner,
  );
  collar.position.set(0, 0.16, 0.02);
  body.add(collar);

  // Wide flared sleeves are part of the upper torso silhouette
  for (const sx of [-1, 1]) {
    const sleeve = new T.Mesh(
      new T.CylinderGeometry(0.16, 0.22, 0.32, 10),
      outer,
    );
    sleeve.rotation.z = sx * 1.0;
    sleeve.position.set(sx * 0.27, 0.1, 0);
    body.add(sleeve);
  }

  // Sash (golden belt with hanging tail)
  const sashMesh = new T.Mesh(
    new T.CylinderGeometry(0.255, 0.255, 0.1, 16),
    sashMat,
  );
  sashMesh.position.y = -0.18;
  body.add(sashMesh);
  const sashTail = new T.Mesh(new T.PlaneGeometry(0.18, 0.6, 1, 4), sashMat);
  sashTail.material.side = T.DoubleSide;
  sashTail.position.set(0, -0.5, 0.21);
  body.add(sashTail);

  // --- ARMS (cylinders + small spherical hands) --------------------------
  const armL = new T.Group();
  armL.position.set(-0.3, 0.05, 0);
  const upperArmL = cyl(0.06, 0.4, inner, 0, -0.2, 0, 8);
  armL.add(upperArmL);
  const handL = new T.Group();
  handL.position.y = -0.42;
  handL.add(sphere(0.07, MAT.skin, 0, 0, 0, 8));
  armL.add(handL);
  body.add(armL);

  const armR = new T.Group();
  armR.position.set(0.3, 0.05, 0);
  const upperArmR = cyl(0.06, 0.4, inner, 0, -0.2, 0, 8);
  armR.add(upperArmR);
  const handR = new T.Group();
  handR.position.y = -0.42;
  handR.add(sphere(0.07, MAT.skin, 0, 0, 0, 8));
  armR.add(handR);
  body.add(armR);

  // --- HEAD (sphere + face + hair bun + ornamental headpiece) ------------
  const head = new T.Group();
  head.position.y = 0.42;
  body.add(head);

  // Face (skin sphere - slightly oval)
  const face = new T.Mesh(new T.SphereGeometry(0.16, 14, 10), MAT.skin);
  face.scale.set(1.0, 1.05, 0.95);
  head.add(face);
  // Eyes (tiny dark dots)
  head.add(sphere(0.022, MAT.black, 0.06, 0.04, 0.14, 6));
  head.add(sphere(0.022, MAT.black, -0.06, 0.04, 0.14, 6));
  // Cheeks (faint pink)
  head.add(sphere(0.025, MAT.pink, 0.1, -0.01, 0.13, 6));
  head.add(sphere(0.025, MAT.pink, -0.1, -0.01, 0.13, 6));
  // Mouth (small red dab)
  head.add(box(0.04, 0.012, 0.01, MAT.deepRed, 0, -0.06, 0.155));

  // Hair (covers back and top of head)
  const hairBack = new T.Mesh(
    new T.SphereGeometry(0.165, 12, 10, 0, Math.PI * 2, 0, Math.PI / 2),
    hairMat,
  );
  hairBack.position.y = 0.02;
  head.add(hairBack);
  // Hair bun on top of head
  const bun = new T.Mesh(new T.SphereGeometry(0.1, 10, 8), hairMat);
  bun.position.y = 0.2;
  head.add(bun);
  // Ornamental hairpin / 步摇 - gold disc with red gem dangling
  const pin = new T.Mesh(
    new T.CylinderGeometry(0.08, 0.08, 0.02, 12),
    MAT.gold,
  );
  pin.position.set(0, 0.21, 0.06);
  pin.rotation.x = -0.4;
  head.add(pin);
  head.add(sphere(0.04, MAT.deepRed, 0.0, 0.16, 0.14, 8));

  // Headpiece crown (mini tiered band)
  const crown = new T.Group();
  for (let i = 0; i < 5; i++) {
    const a = (i - 2) * 0.34;
    const peg = new T.Mesh(new T.ConeGeometry(0.025, 0.1, 5), MAT.gold);
    peg.position.set(Math.sin(a) * 0.16, 0.18, Math.cos(a) * 0.05);
    peg.rotation.z = -a * 0.6;
    crown.add(peg);
  }
  head.add(crown);

  group.scale.setScalar(scale);

  return { group, body, head, armL, armR, handL, handR, sashMesh };
}

/* ========================================================================
 *  ANIMAL HELPERS  (cats / dogs / birds)
 *
 *  Each builder returns a Group plus animation pivots so a caller can
 *  produce simple idle or walk-cycle motion in stepWorld.
 * ====================================================================== */

const CAT_BODY_MAT = new T.MeshStandardMaterial({
  color: "#dcb079",
  roughness: 0.85,
});
const CAT_DARK_MAT = new T.MeshStandardMaterial({
  color: "#2b1b0e",
  roughness: 0.85,
});
const DOG_BODY_MAT = new T.MeshStandardMaterial({
  color: "#7d4a25",
  roughness: 0.9,
});
const DOG_FUR_MAT = new T.MeshStandardMaterial({
  color: "#3a2412",
  roughness: 0.95,
});
const BIRD_MATS = [
  new T.MeshStandardMaterial({ color: "#3c5b8a", roughness: 0.8 }), // dove blue
  new T.MeshStandardMaterial({ color: "#a02525", roughness: 0.8 }), // sparrow red
  new T.MeshStandardMaterial({ color: "#2e7a32", roughness: 0.8 }), // green finch
  new T.MeshStandardMaterial({ color: "#d8b339", roughness: 0.7 }), // golden bird
];

/**
 * Stylized low-poly cat.  Body, head, ears, tail.
 * @returns {{group:T.Group, head:T.Group, tail:T.Group}}
 */
export function makeCat() {
  const g = new T.Group();
  // Body
  const body = new T.Mesh(new T.SphereGeometry(0.2, 14, 10), CAT_BODY_MAT);
  body.scale.set(1.6, 0.9, 0.85);
  body.position.y = 0.2;
  g.add(body);
  // Legs
  for (const sx of [-1, 1])
    for (const sz of [-1, 1]) {
      const leg = cyl(0.04, 0.18, CAT_BODY_MAT, sx * 0.2, 0.09, sz * 0.1, 6);
      g.add(leg);
    }
  // Head
  const head = new T.Group();
  head.position.set(0.3, 0.3, 0);
  const skull = new T.Mesh(new T.SphereGeometry(0.13, 12, 10), CAT_BODY_MAT);
  head.add(skull);
  // Ears (cones)
  for (const sx of [-1, 1]) {
    const ear = cone(0.05, 0.1, CAT_BODY_MAT, sx * 0.07, 0.1, -0.02, 4);
    head.add(ear);
  }
  // Eyes
  head.add(sphere(0.02, MAT.gold, 0.05, 0.02, 0.1, 6));
  head.add(sphere(0.02, MAT.gold, -0.05, 0.02, 0.1, 6));
  // Nose dot
  head.add(sphere(0.015, CAT_DARK_MAT, 0, -0.02, 0.13, 5));
  // Whiskers (small thin bars)
  for (const sx of [-1, 1]) {
    head.add(box(0.1, 0.005, 0.005, MAT.ivory, sx * 0.08, -0.02, 0.1));
  }
  g.add(head);
  // Tail
  const tail = new T.Group();
  tail.position.set(-0.3, 0.22, 0);
  const tailMesh = cyl(0.03, 0.4, CAT_BODY_MAT, 0, 0.2, 0, 6);
  tail.add(tailMesh);
  tail.rotation.z = -0.4;
  g.add(tail);
  return { group: g, head, tail };
}

/**
 * Stylized low-poly dog.  Body, head, ears, tail, legs (each a pivot for walk).
 * @returns {{group:T.Group, head:T.Group, tail:T.Group, legs:T.Group[]}}
 */
export function makeDog() {
  const g = new T.Group();
  const body = new T.Mesh(new T.SphereGeometry(0.26, 14, 10), DOG_BODY_MAT);
  body.scale.set(1.6, 0.9, 0.9);
  body.position.y = 0.3;
  g.add(body);

  // Legs (4 pivots so we can swing them while walking)
  /** @type {T.Group[]} */
  const legs = [];
  for (const sx of [-1, 1])
    for (const sz of [-1, 1]) {
      const leg = new T.Group();
      leg.position.set(sx * 0.18, 0.3, sz * 0.1);
      leg.add(cyl(0.05, 0.3, DOG_BODY_MAT, 0, -0.15, 0, 6));
      g.add(leg);
      legs.push(leg);
    }

  const head = new T.Group();
  head.position.set(0.36, 0.45, 0);
  const skull = new T.Mesh(new T.SphereGeometry(0.16, 12, 10), DOG_BODY_MAT);
  skull.scale.set(1.2, 1.0, 0.95);
  head.add(skull);
  // Snout
  head.add(box(0.18, 0.1, 0.1, DOG_BODY_MAT, 0.08, -0.04, 0));
  // Eyes
  head.add(sphere(0.025, MAT.black, 0.04, 0.05, 0.12, 6));
  head.add(sphere(0.025, MAT.black, -0.04, 0.05, 0.12, 6));
  // Nose (black)
  head.add(sphere(0.03, MAT.black, 0.18, -0.04, 0.0, 6));
  // Floppy ears
  for (const sx of [-1, 1]) {
    const ear = box(0.04, 0.18, 0.1, DOG_FUR_MAT, sx * 0.1, 0.05, -0.06);
    ear.rotation.z = sx * 0.4;
    head.add(ear);
  }
  g.add(head);

  // Wagging tail (pivoted at back of body)
  const tail = new T.Group();
  tail.position.set(-0.36, 0.36, 0);
  tail.add(cyl(0.04, 0.32, DOG_BODY_MAT, 0, 0.16, 0, 6));
  tail.rotation.z = -0.6;
  g.add(tail);

  return { group: g, head, tail, legs };
}

/**
 * Stylized low-poly bird (sparrow / dove).  Body + wings that flap.
 * @returns {{group:T.Group, body:T.Group, wingL:T.Mesh, wingR:T.Mesh, head:T.Group}}
 */
export function makeBird({ matIndex = 0 } = {}) {
  const g = new T.Group();
  const body = new T.Group();
  body.position.y = 0.18;
  g.add(body);
  const mat = BIRD_MATS[matIndex % BIRD_MATS.length];
  const torso = new T.Mesh(new T.SphereGeometry(0.1, 12, 8), mat);
  torso.scale.set(1.3, 0.9, 0.9);
  body.add(torso);
  // Tail
  const tail = new T.Mesh(new T.ConeGeometry(0.05, 0.12, 5), mat);
  tail.rotation.z = Math.PI / 2;
  tail.position.set(-0.13, 0, 0);
  body.add(tail);
  // Head
  const head = new T.Group();
  head.position.set(0.1, 0.05, 0);
  const skull = new T.Mesh(new T.SphereGeometry(0.07, 10, 8), mat);
  head.add(skull);
  const beak = new T.Mesh(new T.ConeGeometry(0.03, 0.08, 5), MAT.gold);
  beak.rotation.z = -Math.PI / 2;
  beak.position.set(0.08, -0.01, 0);
  head.add(beak);
  head.add(sphere(0.018, MAT.black, 0.02, 0.02, 0.06, 6));
  head.add(sphere(0.018, MAT.black, 0.02, 0.02, -0.06, 6));
  body.add(head);
  // Wings (planes that flap by rotating around their inner edge)
  const wingGeom = new T.PlaneGeometry(0.18, 0.1, 1, 1);
  const wingL = new T.Mesh(wingGeom, mat);
  wingL.material.side = T.DoubleSide;
  wingL.position.set(-0.03, 0.04, 0.1);
  wingL.rotation.x = Math.PI / 2;
  body.add(wingL);
  const wingR = new T.Mesh(wingGeom, mat);
  wingR.material.side = T.DoubleSide;
  wingR.position.set(-0.03, 0.04, -0.1);
  wingR.rotation.x = -Math.PI / 2;
  body.add(wingR);
  // Legs (tiny twigs)
  for (const sz of [-1, 1]) {
    g.add(cyl(0.012, 0.1, MAT.darkWood, 0, 0.06, sz * 0.04, 5));
  }
  return { group: g, body, wingL, wingR, head };
}

/* ========================================================================
 *  COMMON DECOR HELPERS
 * ====================================================================== */

export function makeTree(opts = {}) {
  const g = new T.Group();
  g.add(cyl(0.13, 1.4, MAT.darkWood, 0, 0.7, 0, 10));
  const layers = opts.layers ?? 3;
  for (let i = 0; i < layers; i++) {
    const r = 0.85 - i * 0.18;
    const h = 1.0 - i * 0.18;
    const c = new T.Mesh(new T.ConeGeometry(r, h, 12), MAT.pine);
    c.position.y = 1.3 + i * 0.6;
    g.add(c);
  }
  if (opts.x !== undefined) g.position.set(opts.x, 0, opts.z ?? 0);
  return g;
}

/**
 * Hanging red palace lantern with a swing pivot, gold caps, and tassels.
 * The body uses an emissive material so it appears to glow at dusk.
 */
export function makeLantern() {
  const swing = new T.Group();
  swing.add(cyl(0.025, 0.7, MAT.gold, 0, -0.35, 0, 6));

  // Clone the emissive material so each lantern can flicker independently.
  const bodyMat = MAT.lanternRed.clone();
  const body = new T.Mesh(new T.SphereGeometry(0.32, 16, 12), bodyMat);
  body.scale.y = 0.85;
  body.position.y = -0.95;
  swing.add(body);
  // Stash references for callers that want to flicker the glow.
  swing.userData.lanternBody = body;
  swing.userData.lanternMat = bodyMat;
  swing.userData.baseEmissive = bodyMat.emissiveIntensity ?? 0.6;

  swing.add(cyl(0.16, 0.06, MAT.gold, 0, -0.6, 0, 12));
  swing.add(cyl(0.16, 0.06, MAT.gold, 0, -1.3, 0, 12));

  const tasselGroup = new T.Group();
  for (let i = 0; i < 4; i++) {
    tasselGroup.add(
      box(
        0.04,
        0.36,
        0.04,
        MAT.gold,
        Math.cos((i * Math.PI) / 2) * 0.05,
        -0.18,
        Math.sin((i * Math.PI) / 2) * 0.05,
      ),
    );
  }
  tasselGroup.position.y = -1.5;
  swing.add(tasselGroup);

  return swing;
}

/* ========================================================================
 *  TREE VARIANTS
 * ====================================================================== */

/** Stylized cherry blossom tree. */
export function makeCherryTree() {
  const g = new T.Group();
  g.add(cyl(0.13, 1.4, MAT.darkWood, 0, 0.7, 0, 8));
  // Pink blossom canopy of overlapping spheres
  const offsets = [
    [0, 1.6, 0, 0.7],
    [0.4, 1.5, 0.3, 0.45],
    [-0.4, 1.55, 0.25, 0.45],
    [0.2, 1.7, -0.3, 0.45],
    [-0.25, 1.45, -0.35, 0.42],
  ];
  offsets.forEach(([dx, dy, dz, r]) => {
    g.add(sphere(r, MAT.pink, dx, dy, dz, 12));
  });
  return g;
}

/** Stylized peach tree (green leaves + scattered pink fruit). */
export function makePeachTree() {
  const g = new T.Group();
  g.add(cyl(0.12, 1.2, MAT.darkWood, 0, 0.6, 0, 8));
  g.add(sphere(0.6, MAT.leaf, 0, 1.5, 0, 12));
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * Math.PI * 2;
    g.add(
      sphere(
        0.1,
        MAT.pink,
        Math.cos(a) * 0.5,
        1.5 + Math.sin(i * 1.7) * 0.3,
        Math.sin(a) * 0.5,
        8,
      ),
    );
  }
  return g;
}

/** Stylized weeping willow with hanging branches (a 3-tier cone canopy). */
export function makeWillowTree() {
  const g = new T.Group();
  g.add(cyl(0.12, 1.6, MAT.darkWood, 0, 0.8, 0, 8));
  // Drooping branches (cones pointing downward, arranged in a ring)
  const ring = 9;
  for (let i = 0; i < ring; i++) {
    const a = (i / ring) * Math.PI * 2;
    const branch = new T.Mesh(new T.ConeGeometry(0.18, 1.2, 6), MAT.emerald);
    branch.position.set(Math.cos(a) * 0.55, 1.3, Math.sin(a) * 0.55);
    branch.rotation.x = Math.PI;
    branch.rotation.z = Math.cos(a) * 0.25;
    branch.rotation.y = a;
    g.add(branch);
  }
  // Top crown
  g.add(sphere(0.5, MAT.emerald, 0, 1.85, 0, 10));
  return g;
}

/** Compact pine tree (overlapping ring of cones). */
export function makePineTree() {
  return makeTree({ layers: 4 });
}

/* ========================================================================
 *  FLOWER + FLOWER FIELD HELPER (used in gardens / fields)
 * ====================================================================== */

const FLOWER_COLOR_NAMES = [
  "pink",
  "rose",
  "lemon",
  "orange",
  "white",
  "purple",
];

/** Cluster of N random tiny flowers in a rectangular footprint.
 *  Returns a Group plus a list of sway pivots so the consumer can animate. */
export function makeFlowerField({
  width = 6,
  depth = 4,
  count = 80,
  seed = 1,
} = {}) {
  const g = new T.Group();
  const flowers = [];
  // Tiny LCG for deterministic placement
  let s = seed >>> 0;
  const rand = () => {
    s = (s * 1664525 + 1013904223) >>> 0;
    return s / 4294967296;
  };
  for (let i = 0; i < count; i++) {
    const px = (rand() - 0.5) * width;
    const pz = (rand() - 0.5) * depth;
    const c =
      MAT[FLOWER_COLOR_NAMES[Math.floor(rand() * FLOWER_COLOR_NAMES.length)]];
    const pivot = new T.Group();
    pivot.position.set(px, 0, pz);
    const stem = cyl(0.02, 0.28 + rand() * 0.08, MAT.leaf, 0, 0.16, 0, 5);
    pivot.add(stem);
    const head = sphere(0.08 + rand() * 0.04, c, 0, 0.32 + rand() * 0.05, 0, 8);
    pivot.add(head);
    g.add(pivot);
    flowers.push({ pivot, phase: rand() * 6 });
  }
  return { group: g, flowers };
}

/* ========================================================================
 *  AUSPICIOUS CLOUD HELPER (祥雲)
 *    Creates a single stylized "scroll" cloud group from flattened
 *    spheres + a torus arc tail.
 * ====================================================================== */

const cloudMat = new T.MeshStandardMaterial({
  color: "#ffe7c4",
  emissive: "#ff9c5e",
  emissiveIntensity: 0.18,
  roughness: 1.0,
  transparent: true,
  opacity: 0.85,
  depthWrite: false,
});

export function makeCloudGroup({ size = 1.4, puffs = 4, seed = 0 } = {}) {
  const g = new T.Group();
  let s = (seed + 17) >>> 0;
  const rand = () => {
    s = (s * 1664525 + 1013904223) >>> 0;
    return s / 4294967296;
  };
  for (let p = 0; p < puffs; p++) {
    const r = size * (0.7 + rand() * 0.5);
    const puff = new T.Mesh(new T.SphereGeometry(r, 12, 8), cloudMat);
    puff.position.set(
      p * size * 1.2 - puffs * size * 0.5,
      (rand() - 0.5) * size * 0.4,
      (rand() - 0.5) * size * 0.4,
    );
    puff.scale.set(1.0, 0.45, 1.0);
    g.add(puff);
  }
  // Curling auspicious tail
  const curl = new T.Mesh(
    new T.TorusGeometry(size * 0.95, size * 0.32, 6, 14, Math.PI * 1.4),
    cloudMat,
  );
  curl.position.x = puffs * size * 0.55;
  curl.scale.set(1.0, 0.4, 0.6);
  curl.rotation.z = -0.4;
  g.add(curl);
  // Mirror curl on the other side
  const curl2 = new T.Mesh(
    new T.TorusGeometry(size * 0.65, size * 0.22, 6, 12, Math.PI * 1.2),
    cloudMat,
  );
  curl2.position.x = -puffs * size * 0.55;
  curl2.scale.set(1.0, 0.4, 0.6);
  curl2.rotation.z = 0.4 + Math.PI;
  g.add(curl2);
  return g;
}

/** Bronze incense burner (鼎) tripod cauldron. */
export function makeIncenseBurner() {
  const g = new T.Group();
  for (let i = 0; i < 3; i++) {
    const leg = cyl(
      0.08,
      0.45,
      MAT.bronze,
      Math.cos((i * 2 * Math.PI) / 3) * 0.28,
      0.225,
      Math.sin((i * 2 * Math.PI) / 3) * 0.28,
      8,
    );
    leg.rotation.z = Math.cos((i * 2 * Math.PI) / 3) * -0.18;
    leg.rotation.x = Math.sin((i * 2 * Math.PI) / 3) * 0.18;
    g.add(leg);
  }
  const belly = new T.Mesh(
    new T.CylinderGeometry(0.42, 0.32, 0.55, 18),
    MAT.bronze,
  );
  belly.position.y = 0.6;
  g.add(belly);
  g.add(torus(0.42, 0.05, MAT.brass, 0, 0.88, 0));
  const lid = new T.Mesh(
    new T.SphereGeometry(0.4, 18, 10, 0, Math.PI * 2, 0, Math.PI / 2),
    MAT.bronze,
  );
  lid.position.y = 0.88;
  g.add(lid);
  g.add(sphere(0.08, MAT.gold, 0, 1.25, 0, 10));
  for (const sx of [-1, 1]) {
    const ear = new T.Mesh(
      new T.TorusGeometry(0.08, 0.025, 8, 14, Math.PI),
      MAT.bronze,
    );
    ear.position.set(sx * 0.42, 0.85, 0);
    ear.rotation.y = Math.PI / 2;
    ear.rotation.z = (sx * Math.PI) / 2;
    g.add(ear);
  }
  return g;
}
