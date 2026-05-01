// @ts-check
//
// Forbidden City — Environment
// ============================
//
// Single canonical home for the natural-world wrappers around the city:
//
//   - Moat             (subdivided plane with sinusoidal wave + flow strips)
//   - GoldenSky        (gradient sky-dome backdrop)
//   - MountainRing     (three-tier procedurally placed cone mountains)
//   - AuspiciousClouds (slowly drifting puff-cloud halo above the city)

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

import { MAT, box, cone, makeCloudGroup } from "./utils.js";

/* =========================================================================
 *  MOAT — subdivided plane with sinusoidal vertex displacement.
 *
 *  In addition to wave displacement, each segment has a row of pale "flow
 *  strips" — thin semi-transparent planes that scroll along the segment so
 *  the water visibly circulates clockwise around the city.
 * ========================================================================= */

export class Moat extends GrObject {
  /** @param {{size?:number, width?:number, name?:string}} [opts] */
  constructor({ size = 92, width = 6, name } = {}) {
    const g = new T.Group();
    const half = size / 2;

    function makeSegment(w, d, x, z) {
      const geom = new T.PlaneGeometry(w, d, 30, 6);
      geom.rotateX(-Math.PI / 2);
      const mesh = new T.Mesh(geom, MAT.water);
      mesh.position.set(x, 0.05, z);
      return mesh;
    }

    /* Segment definitions: width, depth, centerX, centerZ, axis along
     * which length runs, and flow direction (+1 / -1).  The flow
     * circulates clockwise (viewed from above) around the city.       */
    const sCx = 0,
      sCz = -half + width / 2 - 1.0;
    const nCx = 0,
      nCz = half - width / 2 + 1.0;
    const wCx = -half + width / 2 - 1.0,
      wCz = 0;
    const eCx = half - width / 2 + 1.0,
      eCz = 0;
    const segDefs = [
      { w: size, d: width, cx: sCx, cz: sCz, axis: "x", dir: 1 },
      { w: size, d: width, cx: nCx, cz: nCz, axis: "x", dir: -1 },
      { w: width, d: size - width * 2, cx: wCx, cz: wCz, axis: "z", dir: -1 },
      { w: width, d: size - width * 2, cx: eCx, cz: eCz, axis: "z", dir: 1 },
    ];

    const segments = [];
    const ripples = [];

    const deepWaterMat = new T.MeshStandardMaterial({
      color: "#0d2b3a",
      roughness: 0.7,
      metalness: 0.0,
    });
    const stripMat = new T.MeshBasicMaterial({
      color: "#bfe2f4",
      transparent: true,
      opacity: 0.45,
      depthWrite: false,
      side: T.DoubleSide,
    });
    const foamMat = new T.MeshBasicMaterial({
      color: "#ffffff",
      transparent: true,
      opacity: 0.35,
      depthWrite: false,
      side: T.DoubleSide,
    });

    segDefs.forEach((def) => {
      const bottom = new T.Mesh(
        new T.PlaneGeometry(def.w, def.d, 1, 1),
        deepWaterMat,
      );
      bottom.rotation.x = -Math.PI / 2;
      bottom.position.set(def.cx, -0.3, def.cz);
      g.add(bottom);

      const seg = makeSegment(def.w, def.d, def.cx, def.cz);
      g.add(seg);
      segments.push(seg);

      const segLen = def.axis === "x" ? def.w : def.d;
      const segCross = def.axis === "x" ? def.d : def.w;
      for (let k = 0; k < 5; k++) {
        const u0 = (k / 5) * segLen;
        const stripL = 1.6 + (k % 2) * 0.6;
        const stripW = segCross * (0.55 + (k % 3) * 0.1);
        const ripple = new T.Mesh(
          new T.PlaneGeometry(stripL, stripW),
          k === 0 || k === 3 ? foamMat : stripMat,
        );
        ripple.rotation.x = -Math.PI / 2;
        if (def.axis === "z") ripple.rotation.z = Math.PI / 2;
        ripple.position.y = 0.18 + (k % 2) * 0.02;
        if (def.axis === "x") {
          ripple.position.x = def.cx - segLen / 2 + u0;
          ripple.position.z = def.cz;
        } else {
          ripple.position.x = def.cx;
          ripple.position.z = def.cz - segLen / 2 + u0;
        }
        g.add(ripple);
        ripples.push({
          mesh: ripple,
          axis: def.axis,
          dir: def.dir,
          segLen,
          cx: def.cx,
          cz: def.cz,
          u: u0,
          stripL,
        });
      }
    });

    /* Stone banks. */
    for (const [w, d, x, z] of [
      [size + 1, 0.4, 0, -half + width / 2 - 1.0],
      [size + 1, 0.4, 0, half - width / 2 + 1.0],
      [0.4, size, -half + width / 2 - 1.0, 0],
      [0.4, size, half - width / 2 + 1.0, 0],
    ]) {
      g.add(box(w, 0.3, d, MAT.greyStone, x, 0.2, z));
    }

    /* Foam rings near each gate bridge — small transparent torus that pulses. */
    const foamRings = [];
    const ringMat = new T.MeshBasicMaterial({
      color: "#ffffff",
      transparent: true,
      opacity: 0.7,
      depthWrite: false,
    });
    for (const r of [
      { x: 0, z: sCz - 0.2 },
      { x: 0, z: nCz + 0.2 },
      { x: wCx - 0.2, z: 0 },
      { x: eCx + 0.2, z: 0 },
    ]) {
      for (let k = 0; k < 2; k++) {
        const ring = new T.Mesh(new T.TorusGeometry(0.4, 0.06, 6, 16), ringMat);
        ring.rotation.x = -Math.PI / 2;
        ring.position.set(r.x, 0.22, r.z);
        g.add(ring);
        foamRings.push({ mesh: ring, x: r.x, z: r.z, phase: k * Math.PI });
      }
    }

    super(name || "Wide Flowing Moat (護城河)", g);

    this.segments = segments;
    this.ripples = ripples;
    this.foamRings = foamRings;
    this.t = 0;
    this.flowSpeed = 1.4;
  }

  stepWorld(delta) {
    const dt = delta / 1000;
    this.t += dt;
    for (const seg of this.segments) {
      const pos = seg.geometry.attributes.position;
      for (let i = 0; i < pos.count; i++) {
        const x = pos.getX(i),
          z = pos.getZ(i);
        const y =
          Math.sin(this.t * 1.6 + x * 0.3 + z * 0.2) * 0.07 +
          Math.cos(this.t * 1.1 + x * 0.15 - z * 0.18) * 0.05;
        pos.setY(i, y);
      }
      pos.needsUpdate = true;
      seg.geometry.computeVertexNormals();
    }
    for (const r of this.ripples) {
      r.u += dt * this.flowSpeed * r.dir;
      while (r.u > r.segLen) r.u -= r.segLen;
      while (r.u < 0) r.u += r.segLen;
      const start = -r.segLen / 2;
      if (r.axis === "x") r.mesh.position.x = r.cx + start + r.u;
      else r.mesh.position.z = r.cz + start + r.u;
      const s = 1 + Math.sin(this.t * 1.7 + r.u * 0.3) * 0.08;
      r.mesh.scale.set(s, 1, 1);
    }
    for (const ring of this.foamRings) {
      const k = (Math.sin(this.t * 1.6 + ring.phase) + 1) * 0.5;
      ring.mesh.scale.setScalar(0.6 + k * 1.4);
      // @ts-ignore — MeshBasicMaterial supports opacity
      ring.mesh.material.opacity = 0.55 * (1 - k);
    }
  }
}

/* =========================================================================
 *  GOLDEN SKY DOME — large inverted sphere with a vertical gradient
 *  CanvasTexture (cream zenith → rust horizon).  Sets the warm sunset mood.
 * ========================================================================= */

function buildGoldenSkyTexture() {
  const c = document.createElement("canvas");
  c.width = 32;
  c.height = 256;
  const ctx = c.getContext("2d");
  const grad = ctx.createLinearGradient(0, 0, 0, 256);
  grad.addColorStop(0.0, "#fff5d8");
  grad.addColorStop(0.3, "#ffd58a");
  grad.addColorStop(0.6, "#f7a96b");
  grad.addColorStop(0.85, "#cc6630");
  grad.addColorStop(1.0, "#7a3018");
  ctx.fillStyle = grad;
  ctx.fillRect(0, 0, 32, 256);
  const tex = new T.CanvasTexture(c);
  tex.colorSpace = T.SRGBColorSpace;
  return tex;
}

export class GoldenSky extends GrObject {
  /** @param {{radius?:number, name?:string}} [opts] */
  constructor({ radius = 220, name } = {}) {
    const tex = buildGoldenSkyTexture();
    const mat = new T.MeshBasicMaterial({
      map: tex,
      side: T.BackSide,
      depthWrite: false,
      fog: false,
    });
    const dome = new T.Mesh(new T.SphereGeometry(radius, 32, 16), mat);
    dome.renderOrder = -1;
    super(name || "Golden Sunset Sky (祥光)", dome);
  }
}

/* =========================================================================
 *  MOUNTAIN RANGE — 3 layered rings of cones with snow caps on the
 *  taller peaks of the outer two layers.
 * ========================================================================= */

/** Tiny deterministic PRNG. */
function mulberry32(seed) {
  let a = seed >>> 0;
  return function () {
    a = (a + 0x6d2b79f5) | 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

export class MountainRing extends GrObject {
  /** @param {{name?:string}} [opts] */
  constructor({ name } = {}) {
    const g = new T.Group();

    const layers = [
      {
        count: 24,
        baseR: 105,
        baseH: 28,
        jitterH: 14,
        color: "#2c3a36",
        snow: true,
      },
      {
        count: 28,
        baseR: 82,
        baseH: 16,
        jitterH: 10,
        color: "#3c4f47",
        snow: true,
      },
      {
        count: 30,
        baseR: 64,
        baseH: 6,
        jitterH: 4,
        color: "#4f6357",
        snow: false,
      },
    ];

    let seed = 0xc0ffee;
    layers.forEach((L) => {
      const mat = new T.MeshStandardMaterial({
        color: L.color,
        roughness: 0.95,
      });
      const matSnow = new T.MeshStandardMaterial({
        color: "#e2eae5",
        roughness: 0.85,
      });
      const rand = mulberry32(seed++);
      for (let i = 0; i < L.count; i++) {
        const angle = (i / L.count) * Math.PI * 2 + rand() * 0.15;
        const r = L.baseR + (rand() - 0.5) * 12;
        const h = L.baseH + rand() * L.jitterH;
        const baseR = 4 + rand() * 5;
        const cx = Math.cos(angle) * r;
        const cz = Math.sin(angle) * r;
        const sides = 5 + Math.floor(rand() * 3);
        const m = cone(baseR, h, mat, cx, h / 2, cz, sides);
        m.rotation.y = rand() * Math.PI;
        g.add(m);
        if (L.snow && h > L.baseH * 0.7) {
          const snow = cone(
            baseR * 0.5,
            h * 0.32,
            matSnow,
            cx,
            h - h * 0.16,
            cz,
            sides,
          );
          snow.rotation.y = m.rotation.y;
          g.add(snow);
        }
      }
    });

    super(name || "Distant Mountain Range", g);
  }
}

/* =========================================================================
 *  AUSPICIOUS CLOUDS (騰雲) — drifting in a slow ring above the city.
 * ========================================================================= */

export class AuspiciousClouds extends GrObject {
  /** @param {{count?:number, baseRadius?:number, height?:number, name?:string}} [opts] */
  constructor({ count = 12, baseRadius = 70, height = 32, name } = {}) {
    const g = new T.Group();
    const clouds = [];
    let seed = 0xa17ec01d;
    const rand = () => {
      seed = (seed * 1664525 + 1013904223) >>> 0;
      return seed / 4294967296;
    };
    for (let i = 0; i < count; i++) {
      const cloud = makeCloudGroup({
        size: 1.6 + rand() * 1.4,
        puffs: 3 + Math.floor(rand() * 3),
        seed: i * 13,
      });
      const angle = (i / count) * Math.PI * 2 + (rand() - 0.5) * 0.4;
      const r = baseRadius + (rand() - 0.5) * 30;
      const h = height + (rand() - 0.5) * 18;
      cloud.position.set(Math.cos(angle) * r, h, Math.sin(angle) * r);
      cloud.rotation.y = -angle + Math.PI / 2;
      g.add(cloud);
      clouds.push({
        group: cloud,
        angle,
        r,
        h,
        driftSpeed: 0.005 + rand() * 0.005,
        bobPhase: rand() * 6,
      });
    }
    super(name || "Auspicious Clouds (祥雲)", g);
    this.clouds = clouds;
    this.t = 0;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.clouds.forEach((c) => {
      c.angle += c.driftSpeed * (delta / 1000);
      const wobble = Math.sin(this.t * 0.3 + c.bobPhase) * 1.0;
      c.group.position.set(
        Math.cos(c.angle) * c.r,
        c.h + wobble,
        Math.sin(c.angle) * c.r,
      );
      c.group.rotation.y = -c.angle + Math.PI / 2;
    });
  }
}
