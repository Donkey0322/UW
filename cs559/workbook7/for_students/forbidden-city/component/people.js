// @ts-check
//
// Forbidden City — People
// =======================
//
// Single canonical home for the human-character GrObjects in the scene:
//
//   - CourtyardCrowd     (synchronized phase-offset bowing wave)
//   - Guard              (idle sway with a spear)
//   - StudyRoom          (children + pacing teacher)
//   - WorkingYard        (workshop / laundry / flower / service yards)
//   - ConsortChat        (small consort cluster in courtyard chatter)
//   - ImperialProcession (emperor sedan + bearers + banner carriers
//                         + ministers walking along a Catmull-Rom path)
//   - SedanChair         (separate rideable empty platform)

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

import {
  MAT,
  ROBE_COLORS,
  CONSORT_COLORS,
  box,
  cyl,
  cone,
  sphere,
  makePerson,
  makeConsort,
  pillar,
  tiledRoof,
} from "./utils.js";

import { makeCeremonialBanner } from "./decorations.js";

/* -------------------------------------------------------------------------
 *  NPC micro-variation helpers (deterministic — same scene every reload)
 *
 *  Each character gets its own phase / speed / amplitude so idle loops
 *  never lock-step.  Values are cheap sin() only; no per-frame allocs.
 * --------------------------------------------------------------------- */

/** @param {number} x */
function _hash32(x) {
  let h = x | 0;
  h = (h * 1664525 + 1013904223) >>> 0;
  return h >>> 0;
}

/**
 * @param {number} seed
 * @param {number} lo
 * @param {number} hi
 */
function _npcRange(seed, lo, hi) {
  return lo + (_hash32(seed) / 4294967296) * (hi - lo);
}

/**
 * @param {string} s
 * @param {number} x
 * @param {number} z
 */
function _npcSeed(s, x, z) {
  let h = 0;
  for (let i = 0; i < s.length; i++) {
    h = ((h << 5) - h + s.charCodeAt(i)) | 0;
  }
  return (h ^ (x * 73856093) ^ (z * 19349663)) | 0;
}

/* =========================================================================
 *  COURTYARD CROWD - synchronized bowing wave
 * ========================================================================= */

export class CourtyardCrowd extends GrObject {
  /** @param {{x?:number, z?:number, rows?:number, cols?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, rows = 6, cols = 11, name } = {}) {
    const root = new T.Group();
    root.position.set(x, 0, z);

    const ministers = [];
    // Deterministic LCG so we get the same crowd each run
    let seed = 0x4d1e571 ^ (rows * 31 + cols * 17);
    const rand = () => {
      seed = (seed * 1664525 + 1013904223) >>> 0;
      return seed / 4294967296;
    };

    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        const robe =
          ROBE_COLORS[
            (r * 3 + c * 2 + Math.floor(rand() * 3)) % ROBE_COLORS.length
          ];
        const hat = rand() < 0.25 ? MAT.deepRed : MAT.black;
        const personScale = 0.85 + rand() * 0.18; // 0.85 .. 1.03
        const { group, torso, head } = makePerson({
          robe,
          hat,
          belt: MAT.gold,
          scale: personScale,
        });
        const tablet = box(0.04, 0.42, 0.18, MAT.ivory, 0, 0.85, 0.25);
        torso.add(tablet);
        group.position.set(
          (c - (cols - 1) / 2) * 1.3 + (rand() - 0.5) * 0.2,
          0,
          r * 1.5 + (rand() - 0.5) * 0.15,
        );
        group.rotation.y = Math.PI + (rand() - 0.5) * 0.1;
        root.add(group);
        /* Row-first phase ladder + column sprinkle: rows never bow in
         * lock-step.  Each person also has their own bow frequency /
         * depth / idle timing micro-variation.                         */
        const bowPhase = r * 1.05 + c * 0.28 + rand() * 1.15;
        ministers.push({
          group,
          torso,
          head,
          phase: bowPhase,
          bowDepth: 0.85 + rand() * 0.2,
          freqJitter: 0.88 + rand() * 0.24,
          /* Idle between bows: slow yaw / micro-sway, unique per person */
          idlePhase: rand() * Math.PI * 2,
          idleSpeed: 0.32 + rand() * 0.38,
          /* ~6°–11° — subtle left-right at the waist while upright */
          idleYawAmp: 0.1 + rand() * 0.08,
        });
      }
    }

    super(name || "Court Ministers Bowing in Grand Courtyard", root);

    this.ministers = ministers;
    this.t = 0;
    /** Anchor for the cinematic camera (see lookFromLookAt below). */
    this._ax = x;
    this._az = z;
    this._rows = rows;
    this._cols = cols;
  }

  /**
   * 3/4 elevated view from the SW corner of the courtyard, looking
   * NW past the kneeling ranks toward the Hall of Supreme Harmony.
   * The Hall sits naturally in the background of the shot; the slight
   * target offset (forward + right) places the focal point on the
   * upper-third intersection rather than dead centre.
   */
  lookFromLookAt() {
    const camX = this._ax - 12;
    const camZ = this._az + this._rows * 1.5 + 7;
    /* Look-at biased forward (toward the hall) and slightly right of
     * the crowd centre line, giving rule-of-thirds composition. */
    return [camX, 6.5, camZ, this._ax + 1.5, 2.4, this._az - 2];
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    const baseRate = 0.55;
    this.ministers.forEach((m) => {
      const {
        torso,
        head,
        phase,
        bowDepth,
        freqJitter,
        idlePhase,
        idleSpeed,
        idleYawAmp,
      } = m;
      const wave = Math.sin(
        this.t * baseRate * 2 * Math.PI * freqJitter + phase,
      );
      const bow = Math.max(0, wave) * bowDepth;
      /* Fade idle sway out while bowing deep so the motion stays readable. */
      const idleBlend = 1 - Math.min(1, bow * 1.35);
      const tId = this.t * idleSpeed + idlePhase;
      const swayX = Math.sin(tId * 0.9) * 0.035 * idleBlend;
      const swayY = Math.sin(tId * 0.55 + 1.1) * idleYawAmp * idleBlend;
      const headBob = Math.sin(tId * 0.72 + 0.4) * 0.022 * idleBlend;
      torso.rotation.x = bow + swayX;
      torso.rotation.y = swayY;
      head.rotation.x = bow * 0.4 + headBob;
      head.rotation.y =
        Math.sin(tId * 0.48 + 0.9) * (idleYawAmp * 0.55) * idleBlend;
    });
  }
}

/* =========================================================================
 *  GUARD with spear (idle sway)
 * ========================================================================= */

export class Guard extends GrObject {
  /** @param {{name?:string, x?:number, z?:number, faceY?:number}} [opts] */
  constructor({ name = "Imperial Guard", x = 0, z = 0, faceY = Math.PI } = {}) {
    const { group, torso, head } = makePerson({
      robe: MAT.black,
      hat: MAT.cinnabar,
      belt: MAT.gold,
      scale: 1.25,
    });
    for (let i = -1; i <= 1; i++) {
      torso.add(box(0.5, 0.08, 0.08, MAT.gold, 0, 0.18 + i * 0.12, 0.22));
    }
    const spear = cyl(0.025, 2.5, MAT.gold, 0.34, 1.2, 0, 8);
    spear.rotation.z = 0.08;
    torso.add(spear);
    const blade = cone(0.07, 0.32, MAT.ivory, 0.34, 2.55, 0, 6);
    blade.rotation.z = 0.08;
    torso.add(blade);
    torso.add(sphere(0.07, MAT.deepRed, 0.34, 2.32, 0, 8));
    group.position.set(x, 0, z);
    group.rotation.y = faceY;
    super(name, group);

    const S = _npcSeed(name, x, z);
    this.torso = torso;
    this.head = head;
    this.spear = spear;
    this.blade = blade;
    this.t = _npcRange(S, 0, 4);
    /* Per-guard variation: disciplined motion stays within ~±7° */
    this._ph = _npcRange(S + 1, 0, Math.PI * 2);
    this._spd = _npcRange(S + 2, 0.34, 0.52);
    this._swayZ = _npcRange(S + 3, 0.02, 0.04);
    this._swayY = _npcRange(S + 4, 0.05, 0.09);
    this._headYaw = _npcRange(S + 5, 0.05, 0.1);
    this._headNod = _npcRange(S + 6, 0.018, 0.035);
    this._spearTilt = _npcRange(S + 7, 0.012, 0.028);
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    const u = this.t * this._spd + this._ph;
    this.torso.rotation.z = Math.sin(u * 1.08) * this._swayZ;
    this.torso.rotation.y = Math.sin(u * 0.67 + 1.2) * this._swayY;
    /* Occasional slow head scans — second harmonic stays subtle */
    this.head.rotation.y =
      Math.sin(u * 0.41 + 0.8) * this._headYaw +
      Math.sin(u * 0.19 + 2.1) * (this._headYaw * 0.35);
    this.head.rotation.x = Math.sin(u * 0.31) * this._headNod;
    const baseZ = 0.08;
    const sp = baseZ + Math.sin(u * 0.58 + 0.4) * this._spearTilt;
    this.spear.rotation.z = sp;
    this.blade.rotation.z = sp;
  }
}

/* =========================================================================
 *  STUDY ROOM - 尚書房
 * ========================================================================= */

export class StudyRoom extends GrObject {
  /** @param {{x?:number, z?:number, faceY?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, faceY = 0, name } = {}) {
    const g = new T.Group();

    g.add(box(7.6, 2.4, 4.6, MAT.cinnabar, 0, 1.2, 0));
    const r = tiledRoof(8.6, 5.6, 1.0, MAT.tileYellow, {
      curl: 0.5,
      overhang: 0.5,
    });
    r.position.y = 2.4;
    g.add(r);

    g.add(box(5, 0.18, 1.2, MAT.whiteMarble, 0, 0.42, 3.2));

    const desks = [];
    for (let i = 0; i < 4; i++) {
      const d = new T.Group();
      d.add(box(0.9, 0.5, 0.6, MAT.darkWood, 0, 0.25, 0));
      d.add(box(0.9, 0.05, 0.5, MAT.gold, 0, 0.52, 0));
      d.add(box(0.4, 0.05, 0.3, MAT.ivory, 0, 0.55, 0));
      // Inkstone + brush
      d.add(box(0.18, 0.04, 0.1, MAT.black, 0.2, 0.55, 0.1));
      d.add(cyl(0.012, 0.22, MAT.darkWood, -0.1, 0.6, -0.1, 6));
      d.position.set(-2.4 + i * 1.6, 0.3, 2.5);
      g.add(d);
      desks.push(d);
    }

    const children = [];
    for (let i = 0; i < 4; i++) {
      const robe = [MAT.indigo, MAT.deepRed, MAT.purple, MAT.emerald][i];
      const { group, torso, head } = makePerson({
        robe,
        hat: MAT.gold,
        belt: MAT.gold,
        scale: 0.7,
      });
      group.position.set(-2.4 + i * 1.6, 0.3, 1.7);
      g.add(group);
      children.push({ group, torso, head, phase: i * 0.9 });
    }

    const teacher = makePerson({
      robe: MAT.purple,
      hat: MAT.black,
      belt: MAT.gold,
      scale: 1.05,
      withLegs: true,
    });
    teacher.group.position.set(0, 0.3, 0.8);
    g.add(teacher.group);

    for (const sx of [-3.2, 3.2]) {
      const shelf = new T.Group();
      shelf.add(box(0.4, 1.8, 1.6, MAT.darkWood, 0, 0.9, 0));
      for (let row = 0; row < 4; row++) {
        for (let c = 0; c < 6; c++) {
          shelf.add(
            box(
              0.05,
              0.3,
              0.18,
              [MAT.deepRed, MAT.ivory, MAT.indigo, MAT.lemon][c % 4],
              0.22,
              0.25 + row * 0.4,
              -0.6 + c * 0.22,
            ),
          );
        }
      }
      shelf.position.set(sx, 0.3, 0);
      shelf.rotation.y = sx > 0 ? -Math.PI / 2 : Math.PI / 2;
      g.add(shelf);
    }

    g.position.set(x, 0, z);
    g.rotation.y = faceY;

    super(name || "Royal Children Studying at Shangshufang (尚書房)", g);

    this.children = children;
    this.teacher = teacher;
    this.t = 0;
    this._ax = x;
    this._az = z;
    this._faceY = faceY;
  }

  /**
   * Front-of-classroom view: camera south of the hall, above eye level.
   */
  lookFromLookAt() {
    const d = 14;
    const h = 6.5;
    const cx = this._ax - Math.sin(this._faceY) * d;
    const cz = this._az + Math.cos(this._faceY) * d;
    return [cx, h, cz, this._ax, 2.2, this._az - 2.2];
  }

  stepWorld(delta) {
    this.t += delta / 1000;

    this.children.forEach(({ torso, head, phase }) => {
      torso.rotation.x = -0.35 + Math.sin(this.t * 1.6 + phase) * 0.15;
      head.rotation.y = Math.sin(this.t * 0.9 + phase) * 0.4;
    });

    const tg = this.teacher.group;
    tg.position.x = Math.sin(this.t * 0.5) * 2.2;
    tg.rotation.y = Math.cos(this.t * 0.5) > 0 ? Math.PI / 2 : -Math.PI / 2;
    this.teacher.head.rotation.y = Math.sin(this.t * 1.3) * 0.5;
    // Walking legs
    if (this.teacher.legL && this.teacher.legR) {
      const swing = Math.sin(this.t * 4) * 0.4;
      this.teacher.legL.rotation.x = swing;
      this.teacher.legR.rotation.x = -swing;
    }
  }
}

/* =========================================================================
 *  WORKING YARD - workshop / laundry / flower / service
 * ========================================================================= */

export class WorkingYard extends GrObject {
  /** @param {{name?:string, x?:number, z?:number, kind?:string, faceY?:number}} [opts] */
  constructor({
    name = "Working Yard",
    x = 0,
    z = 0,
    kind = "workshop",
    faceY = 0,
  } = {}) {
    const g = new T.Group();

    g.add(box(7.2, 1.9, 4.4, MAT.brickDeep, 0, 0.95, 0));
    const r = tiledRoof(8.4, 5.4, 1.0, MAT.tileGreen, {
      curl: 0.5,
      overhang: 0.5,
    });
    r.position.y = 1.9;
    g.add(r);

    g.add(box(1.0, 1.4, 0.05, MAT.darkWood, 0, 0.7, -2.22));
    g.add(box(0.6, 0.6, 0.05, MAT.gold, -1.6, 1.1, -2.22));
    g.add(box(0.6, 0.6, 0.05, MAT.gold, 1.6, 1.1, -2.22));
    g.add(box(2.0, 0.32, 0.06, MAT.gold, 0, 1.65, -2.26));

    // Workers
    const workers = [];
    const robe =
      kind === "flowers"
        ? MAT.jade
        : kind === "laundry"
          ? MAT.blue
          : kind === "service"
            ? MAT.indigo
            : MAT.greyStone;
    for (let i = 0; i < 5; i++) {
      const { group, torso, head, legL, legR } = makePerson({
        robe,
        hat: MAT.cinnabar,
        belt: MAT.gold,
        scale: 0.95,
        withLegs: true,
      });
      group.position.set(-2.5 + i * 1.2, 0.05, 3.2);
      group.rotation.y = Math.PI;
      g.add(group);
      const S = _npcSeed(`${name}|${kind}|${i}`, x + i * 0.07, z);
      workers.push({
        group,
        torso,
        head,
        legL,
        legR,
        kind,
        _ph: _npcRange(S, 0, Math.PI * 2),
        _spd: _npcRange(S + 11, 0.8, 1.18),
        _lift: _npcRange(S + 22, 0.028, 0.055),
        _twist: _npcRange(S + 33, 0.88, 1.12),
        _nod: _npcRange(S + 44, 0.015, 0.04),
      });
    }

    const props = [];
    if (kind === "laundry") {
      g.add(box(7, 0.04, 0.04, MAT.darkWood, 0, 1.6, 3.5));
      for (let i = 0; i < 7; i++) {
        const cloth = new T.Mesh(
          new T.PlaneGeometry(0.7, 0.55, 6, 4),
          MAT.white,
        );
        cloth.position.set(-2.5 + i * 0.85, 1.3, 3.5);
        cloth.material.side = T.DoubleSide;
        g.add(cloth);
        props.push({ kind: "cloth", mesh: cloth, phase: i * 0.6 });
      }
      const tub = new T.Mesh(
        new T.CylinderGeometry(0.6, 0.6, 0.4, 18),
        MAT.darkWood,
      );
      tub.position.set(-3.5, 0.25, 3.0);
      g.add(tub);
      const water = new T.Mesh(
        new T.CylinderGeometry(0.55, 0.55, 0.06, 18),
        MAT.water,
      );
      water.position.set(-3.5, 0.45, 3.0);
      g.add(water);
    } else if (kind === "flowers") {
      for (let i = 0; i < 16; i++) {
        const f = sphere(
          0.13,
          [MAT.pink, MAT.lemon, MAT.orange, MAT.purple][i % 4],
          -3.2 + (i % 8) * 0.9,
          0.5,
          3.0 + Math.floor(i / 8) * 0.7,
          8,
        );
        g.add(f);
        props.push({ kind: "flower", mesh: f, phase: i });
      }
      const can = box(0.4, 0.4, 0.4, MAT.bronze, 3.4, 0.55, 3.0);
      g.add(can);
      const spout = cone(0.08, 0.4, MAT.bronze, 3.7, 0.7, 3.0, 8);
      spout.rotation.z = -0.7;
      g.add(spout);
      props.push({ kind: "spout", mesh: spout });
    } else if (kind === "service") {
      // Service yard - 辛者庫: stacks of trays + carrying baskets
      for (let i = 0; i < 5; i++) {
        const basket = box(
          0.5,
          0.35,
          0.5,
          MAT.darkWood,
          -2 + i * 1.0,
          0.25,
          4.0,
        );
        g.add(basket);
        props.push({ kind: "basket", mesh: basket, phase: i });
      }
      // Tray stacks
      for (let i = 0; i < 4; i++) {
        const tray = cyl(0.35, 0.06, MAT.gold, 3.4, 0.18 + i * 0.07, 4.0, 16);
        g.add(tray);
      }
    } else {
      // workshop
      for (let i = 0; i < 4; i++) {
        const c = box(0.7, 0.7, 0.7, MAT.darkWood, -2 + i * 1.3, 0.4, 3.9);
        g.add(c);
        props.push({ kind: "crate", mesh: c, phase: i });
      }
      g.add(box(0.6, 0.4, 0.3, MAT.greyStone, 3, 0.25, 3.6));
      const hammer = cyl(0.05, 0.6, MAT.darkWood, 3, 0.85, 3.2, 6);
      g.add(hammer);
      props.push({ kind: "hammer", mesh: hammer });
    }

    g.position.set(x, 0, z);
    g.rotation.y = faceY;

    super(name, g);

    this.workers = workers;
    this.props = props;
    this.t = Math.random() * 5;
    this.kind = kind;
    this._ax = x;
    this._az = z;
    this._faceY = faceY;
  }

  lookFromLookAt() {
    if (this.kind !== "laundry") {
      return super.lookFromLookAt();
    }
    const d = 14;
    /* Direction from this yard back toward city centre (0,0). */
    const len = Math.max(0.0001, Math.hypot(this._ax, this._az));
    const dx = -this._ax / len;
    const dz = -this._az / len;
    /* Perpendicular horizontal offset → rule-of-thirds composition. */
    const px = -dz,
      pz = dx;
    return [
      this._ax + dx * d + px * 4,
      6.5,
      this._az + dz * d + pz * 4,
      this._ax,
      2.0,
      this._az,
    ];
  }

  stepWorld(delta) {
    this.t += delta / 1000;

    this.workers.forEach((w) => {
      const { torso, head, legL, legR, kind, _ph, _spd, _lift, _twist, _nod } =
        w;
      const u = this.t * _spd + _ph;
      /* makePerson anchors torso at y=0.6 local; never translate in XZ */
      torso.position.x = 0;
      torso.position.z = 0;

      if (kind === "flowers") {
        /* Smooth tending cycle — (1-cos)/2 is C¹ at loop seam */
        const cy = 0.5 * (1 - Math.cos(u * 1.55));
        torso.rotation.x = -0.28 - cy * 0.48 * _twist;
        torso.rotation.y = Math.sin(u * 0.38 + 0.7) * 0.07 * _twist;
        torso.position.y = 0.6 + Math.sin(u * 1.55) * _lift * 0.35;
        head.rotation.x = Math.sin(u * 0.45 + 0.2) * _nod;
        head.rotation.y = Math.sin(u * 0.31 + 1.0) * 0.12;
      } else if (kind === "laundry") {
        const wash = Math.sin(u * 2.55);
        torso.rotation.x = -0.48 + wash * 0.11 * _twist;
        torso.rotation.z = Math.sin(u * 2.55 + 0.65) * 0.24 * _twist;
        torso.rotation.y = Math.sin(u * 0.42 + 0.3) * 0.05;
        torso.position.y = 0.6 + Math.sin(u * 2.55) * _lift * 0.55;
        head.rotation.y = wash * 0.14;
        head.rotation.x = Math.sin(u * 0.9) * (_nod * 0.6);
      } else if (kind === "service") {
        const b = 0.5 * (1 - Math.cos(u * 2.15));
        torso.position.y = 0.6 + b * _lift * 1.1;
        torso.rotation.x = -0.06 * b;
        torso.rotation.y = Math.sin(u * 0.35 + 0.8) * 0.06;
        head.rotation.y = Math.sin(u * 0.72 + 0.4) * 0.26 * _twist;
        head.rotation.x = Math.sin(u * 0.55) * _nod;
        if (legL && legR) {
          const swing = Math.sin(u * 2.85 + 0.4) * 0.38 * _twist;
          legL.rotation.x = swing;
          legR.rotation.x = -swing;
        }
      } else {
        /* workshop — hammering + idle sway */
        const strike = Math.sin(u * 3.35);
        torso.rotation.x = -0.38 + Math.sin(u * 0.85) * 0.06;
        torso.rotation.z = strike * 0.26 * _twist;
        torso.rotation.y = Math.sin(u * 0.4 + 1.2) * 0.055;
        torso.position.y = 0.6 + Math.abs(strike) * _lift * 0.45;
        head.rotation.y = Math.sin(u * 0.95 + 0.6) * 0.22 * _twist;
        head.rotation.x = strike * _nod;
      }
    });

    this.props.forEach((p) => {
      if (p.kind === "cloth") {
        const pos = p.mesh.geometry.attributes.position;
        for (let i = 0; i < pos.count; i++) {
          const x = pos.getX(i);
          pos.setZ(i, Math.sin(this.t * 2 + x * 4 + p.phase) * 0.06);
        }
        pos.needsUpdate = true;
      } else if (p.kind === "flower") {
        p.mesh.rotation.z = Math.sin(this.t + p.phase) * 0.18;
      } else if (p.kind === "spout") {
        p.mesh.rotation.z = -0.7 + Math.sin(this.t * 1.4) * 0.4;
      } else if (p.kind === "hammer") {
        /* Smooth strike cycle (C¹ at the loop seam). */
        p.mesh.rotation.z = 0.5 * (1 - Math.cos(this.t * 4.9)) * -0.58;
      } else if (p.kind === "basket") {
        p.mesh.position.y =
          0.25 + Math.abs(Math.sin(this.t * 2 + p.phase)) * 0.08;
      }
    });
  }
}

/* =========================================================================
 *  SEDAN CHAIR  -  Imperial palanquin (鑾駕) carried by 4 bearers
 *  Stand-alone object that can be placed anywhere; rideable.
 *  Used as the centerpiece of the imperial procession.
 * ========================================================================= */

function makeSedanChair() {
  const g = new T.Group();
  // Carry poles
  const poleLen = 5.0;
  for (const sz of [-1, 1]) {
    const pole = cyl(0.05, poleLen, MAT.darkWood, 0, 1.4, sz * 0.95, 8);
    pole.rotation.z = Math.PI / 2;
    g.add(pole);
  }

  // Cabin (red lacquered box w/ gold trim)
  const cabin = new T.Group();
  cabin.add(box(1.6, 1.5, 1.7, MAT.cinnabar, 0, 0.85, 0));
  // Curtained window
  cabin.add(box(0.8, 0.9, 0.05, MAT.gold, 0, 1.0, 0.86));
  cabin.add(box(0.8, 0.9, 0.05, MAT.gold, 0, 1.0, -0.86));
  cabin.add(box(0.05, 0.9, 0.8, MAT.gold, 0.81, 1.0, 0));
  cabin.add(box(0.05, 0.9, 0.8, MAT.gold, -0.81, 1.0, 0));
  // Curtain (red plane)
  for (const sx of [0.83, -0.83]) {
    const cur = new T.Mesh(new T.PlaneGeometry(0.6, 0.7), MAT.deepRed);
    cur.material.side = T.DoubleSide;
    cur.position.set(sx, 1.0, 0);
    cur.rotation.y = sx > 0 ? -Math.PI / 2 : Math.PI / 2;
    cabin.add(cur);
  }
  // Floor
  cabin.add(box(1.7, 0.1, 1.8, MAT.darkWood, 0, 0.05, 0));
  // Roof: stylized double-pitched canopy
  const canopy = new T.Group();
  canopy.add(box(2.0, 0.1, 2.1, MAT.gold, 0, 1.62, 0));
  // upturned-corner mini hipped roof
  const roof = new T.Mesh(new T.ConeGeometry(1.5, 0.7, 4), MAT.cinnabar);
  roof.rotation.y = Math.PI / 4;
  roof.position.y = 2.05;
  canopy.add(roof);
  // gold tassels at corners
  for (const sx of [-1, 1]) {
    for (const sz of [-1, 1]) {
      canopy.add(box(0.05, 0.55, 0.05, MAT.gold, sx * 0.95, 1.4, sz * 1.0));
      canopy.add(sphere(0.07, MAT.deepRed, sx * 0.95, 1.1, sz * 1.0, 8));
    }
  }
  // Crown ornament
  canopy.add(sphere(0.2, MAT.gold, 0, 2.5, 0, 12));
  cabin.add(canopy);

  // The emperor figurine (visible top half through the canopy)
  const emperor = new T.Group();
  const robe = new T.Mesh(
    new T.CylinderGeometry(0.2, 0.26, 0.5, 14),
    MAT.glazedYellow,
  );
  robe.position.y = 0.25;
  emperor.add(robe);
  const headEm = sphere(0.16, MAT.skin, 0, 0.6, 0, 14);
  emperor.add(headEm);
  // emperor cap
  const cap = cyl(0.15, 0.18, MAT.deepRed, 0, 0.78, 0, 14);
  emperor.add(cap);
  emperor.add(box(0.4, 0.04, 0.06, MAT.gold, 0, 0.92, 0));
  // golden beads dangling from cap
  for (const sx of [-1, 1]) {
    emperor.add(box(0.02, 0.2, 0.02, MAT.gold, sx * 0.18, 0.83, 0));
    emperor.add(sphere(0.04, MAT.gold, sx * 0.18, 0.7, 0, 6));
  }
  emperor.position.set(0, 1.0, 0);
  cabin.add(emperor);

  cabin.position.y = 0.1;
  g.add(cabin);

  return { group: g, cabin, emperor };
}

export class SedanChair extends GrObject {
  /** @param {{x?:number, z?:number, faceY?:number, name?:string, rideable?:boolean, highlighted?:boolean}} [opts] */
  constructor({
    x = 0,
    z = 0,
    faceY = 0,
    name,
    rideable = false,
    highlighted = false,
  } = {}) {
    const built = makeSedanChair();
    built.group.position.set(x, 0, z);
    built.group.rotation.y = faceY;

    super(name || "Imperial Sedan Chair (鑾駕)", built.group);

    this.cabin = built.cabin;
    this.emperor = built.emperor;
    this.t = 0;
    if (rideable) this.rideable = built.group;
    if (highlighted) this.highlighted = true;
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    // Subtle bobbing while bearers walk
    this.cabin.position.y = 0.1 + Math.abs(Math.sin(this.t * 4)) * 0.04;
    this.cabin.rotation.z = Math.sin(this.t * 4) * 0.02;
    // Emperor head turn
    this.emperor.rotation.y = Math.sin(this.t * 0.6) * 0.4;
  }
}

/* =========================================================================
 *  IMPERIAL PROCESSION
 *
 *  A composite GrObject. Inside is:
 *   - 2 banner carriers in front (rotating banners)
 *   - 4 sedan-chair bearers around a sedan chair (rideable)
 *   - 6 ministers walking behind in a 2-row column
 *   - All advance smoothly along a Catmull-Rom path (looping there-and-back)
 *
 *  Walkers swing their legs via a phase offset so they look like a real
 *  procession rather than rolling props.
 * ========================================================================= */

export class ImperialProcession extends GrObject {
  /** @param {{name?:string, pathPoints?:T.Vector3[], rideable?:boolean}} [opts] */
  constructor({ name, pathPoints, rideable = true } = {}) {
    const root = new T.Group();

    /* Dedicated ceremonial lane SOUTH of the bowing crowd (which spans
     * z = 6 .. 13.5) and NORTH of the carp ponds (which we relocated to
     * z = 26 in the scene file). The path arcs gently to keep the
     * procession on the boulevard without ever crossing the crowd.    */
    const pts = pathPoints || [
      new T.Vector3(-26, 0, 21),
      new T.Vector3(-12, 0, 20),
      new T.Vector3(0, 0, 19.5),
      new T.Vector3(12, 0, 20),
      new T.Vector3(26, 0, 21),
    ];
    const curve = new T.CatmullRomCurve3(pts, false, "catmullrom", 0.4);

    // Sedan chair (centerpiece, rideable)
    const sedan = makeSedanChair();
    root.add(sedan.group);

    // 4 bearers around the sedan, holding the carry poles
    const bearers = [];
    for (let i = 0; i < 4; i++) {
      const sz = i < 2 ? -1 : 1;
      const sx = i % 2 === 0 ? -1 : 1;
      const { group, torso, legL, legR } = makePerson({
        robe: MAT.indigo,
        hat: MAT.gold,
        belt: MAT.gold,
        scale: 1.05,
        withLegs: true,
      });
      group.position.set(sx * 1.1, 0, sz * 0.95);
      group.rotation.y = -Math.PI / 2; // facing along procession direction
      // each bearer keeps a hand up touching the pole
      const arm = box(0.06, 0.5, 0.06, MAT.indigo, 0, 1.0, 0);
      arm.rotation.x = -1.0;
      torso.add(arm);
      root.add(group);
      bearers.push({ group, legL, legR, phase: i * 0.6 });
    }

    // 2 banner carriers in front
    const banners = [];
    for (let i = 0; i < 2; i++) {
      const sx = i === 0 ? -1.6 : 1.6;
      const { group, torso, legL, legR } = makePerson({
        robe: MAT.deepRed,
        hat: MAT.cinnabar,
        belt: MAT.gold,
        scale: 1.0,
        withLegs: true,
      });
      group.position.set(sx, 0, -3.6);
      group.rotation.y = -Math.PI / 2;
      // Attach banner to the torso so it travels with them
      const banner = makeCeremonialBanner({
        height: 3.2,
        color: i === 0 ? MAT.deepRed : MAT.gold,
        accent: MAT.gold,
      });
      banner.group.position.set(0, 0.55, 0.15);
      torso.add(banner.group);
      root.add(group);
      banners.push({ group, legL, legR, cloth: banner.cloth, phase: i * 0.4 });
    }

    // 6 ministers walking behind in 2x3 formation
    const ministers = [];
    for (let row = 0; row < 3; row++) {
      for (let col = 0; col < 2; col++) {
        const robe = ROBE_COLORS[(row * 2 + col) % ROBE_COLORS.length];
        const { group, torso, head, legL, legR } = makePerson({
          robe,
          hat: MAT.black,
          belt: MAT.gold,
          scale: 0.95,
          withLegs: true,
        });
        // tablet
        torso.add(box(0.04, 0.42, 0.18, MAT.ivory, 0, 0.85, 0.25));
        const sx = col === 0 ? -0.9 : 0.9;
        group.position.set(sx, 0, 3.6 + row * 1.4);
        group.rotation.y = -Math.PI / 2;
        root.add(group);
        ministers.push({
          group,
          torso,
          head,
          legL,
          legR,
          phase: (row * 2 + col) * 0.5,
        });
      }
    }

    /* Dedicated ride anchor pinned to ROOT (not the sedan cabin) so
     * the cabin's vertical bob does NOT propagate into the camera and
     * give a queasy ride.  Inherits root's rotation so the framework's
     * drive camera (which looks down +Z of the rideable) ends up
     * aligned with the procession's motion direction.                 */
    const rideAnchor = new T.Object3D();
    rideAnchor.position.set(0, 1.5, 0);
    root.add(rideAnchor);

    super(name || "Imperial Procession (御駕儀仗)", root);

    this.root = root;
    this.curve = curve;
    this.sedanGroup = sedan.group;
    this.sedanCabin = sedan.cabin;
    this.sedanEmperor = sedan.emperor;
    this.bearers = bearers;
    this.banners = banners;
    this.ministers = ministers;
    this.rideAnchor = rideAnchor;
    this.t = 0;
    if (rideable) {
      this.rideable = rideAnchor;
      this.highlighted = true;
    }
    /* Solo-view auto-follow: see predraw hook in 07-06-01.js */
    this.followInSolo = true;
  }

  /**
   * Cinematic three-quarter framing of the procession.  Uses an actual
   * world-space bounding box so the camera always sees the entire
   * party (sedan + bearers + banners + ministers) instead of clipping
   * into the bearers' heads or being parked underground.
   */
  /**
   * Cinematic auto-follow framing for solo view (see predraw hook in
   * 07-06-01.js).  Camera floats above and behind the procession
   * along its motion direction, looking forward along the path so
   * the orbit-camera UI never lands behind the bearers' heads.
   */
  lookFromLookAt() {
    this.root.updateMatrixWorld(true);
    const wx = this.root.position.x;
    const wz = this.root.position.z;
    const yaw = this.root.rotation.y;
    /* Motion direction = root's local +Z mapped to world. Three.js Y
     * rotation maps local (0,0,1) -> (sin yaw, 0, cos yaw).          */
    const mx = Math.sin(yaw);
    const mz = Math.cos(yaw);
    const D = 13;
    const H = 5.5;
    return [wx - mx * D, H, wz - mz * D, wx + mx * 1.5, 1.6, wz + mz * 1.5];
  }

  stepWorld(delta) {
    this.t += delta / 1000;

    // Move along the curve. The procession ping-pongs back and forth.
    const tri = (this.t * 0.025) % 2;
    const u = tri < 1 ? tri : 2 - tri; // 0..1 ping-pong
    const point = this.curve.getPoint(u);
    const tan = this.curve.getTangent(u);
    if (tri >= 1) tan.negate();

    this.root.position.copy(point);
    this.root.rotation.y = Math.atan2(tan.x, tan.z);

    // Sedan bob
    this.sedanCabin.position.y = 0.1 + Math.abs(Math.sin(this.t * 4)) * 0.04;
    this.sedanCabin.rotation.z = Math.sin(this.t * 4) * 0.02;
    this.sedanEmperor.rotation.y = Math.sin(this.t * 0.6) * 0.4;

    // Walking gait helper
    const walkLegs = (legL, legR, phase, freq = 4) => {
      if (!legL || !legR) return;
      const swing = Math.sin(this.t * freq + phase) * 0.5;
      legL.rotation.x = swing;
      legR.rotation.x = -swing;
    };

    this.bearers.forEach(({ legL, legR, phase }) =>
      walkLegs(legL, legR, phase),
    );
    this.banners.forEach(({ legL, legR, cloth, phase }) => {
      walkLegs(legL, legR, phase);
      // ripple banner cloth
      const pos = cloth.geometry.attributes.position;
      for (let i = 0; i < pos.count; i++) {
        const y = pos.getY(i);
        pos.setZ(i, Math.sin(this.t * 3 + y * 1.5 + phase) * 0.1);
      }
      pos.needsUpdate = true;
    });
    this.ministers.forEach(({ legL, legR, head, phase }) => {
      walkLegs(legL, legR, phase, 3.6);
      // tablet held forward; tilt slightly forward
      head.rotation.y = Math.sin(this.t * 0.8 + phase) * 0.3;
    });
  }
}

/* =========================================================================
 *  CONSORT CHAT GROUP - 4 ladies in a small clearing chatting
 *  Used near several side palaces to add life.
 * ========================================================================= */

export class ConsortChat extends GrObject {
  /** @param {{x?:number, z?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, name } = {}) {
    const g = new T.Group();
    const ladies = [];
    for (let i = 0; i < 4; i++) {
      const a = (i / 4) * Math.PI * 2;
      const lady = makeConsort({
        outer: CONSORT_COLORS[i],
        inner: CONSORT_COLORS[(i + 2) % CONSORT_COLORS.length],
        sash: MAT.gold,
        scale: 0.95,
      });
      lady.group.position.set(Math.cos(a) * 1.0, 0, Math.sin(a) * 1.0);
      lady.group.rotation.y = -a + Math.PI; // facing the centre
      g.add(lady.group);
      const S = _npcSeed(`consort|${x}|${z}|${i}`, x, z);
      ladies.push({
        ...lady,
        _i: i,
        phase: _npcRange(S, 0, Math.PI * 2),
        spd1: _npcRange(S + 1, 0.62, 1.05),
        spd2: _npcRange(S + 2, 0.5, 0.92),
        yawAmp: _npcRange(S + 3, 0.32, 0.5),
        bodyAmp: _npcRange(S + 4, 0.032, 0.072),
        armAmp: _npcRange(S + 5, 0.2, 0.3),
        blinkPh: _npcRange(S + 6, 0, Math.PI * 2),
        peerAmp: _npcRange(S + 7, 0.06, 0.14),
        peer: (i + 1) % 4,
      });
    }
    g.position.set(x, 0, z);
    super(
      name || `Palace Ladies Chatting (${x.toFixed(1)},${z.toFixed(1)})`,
      g,
    );
    this.ladies = ladies;
    this.t = Math.random() * 3;
    /** World anchor for cinematic framing */
    this._ax = x;
    this._az = z;
  }

  /**
   * Three-quarter courtyard view, framed from the city-interior side
   * of the consort cluster so the view is never blocked by the south
   * wall.  Camera is pulled back toward city centre with a small
   * sideways offset (rule-of-thirds composition).
   */
  lookFromLookAt() {
    const len = Math.max(0.0001, Math.hypot(this._ax, this._az));
    const dx = -this._ax / len;
    const dz = -this._az / len;
    const px = -dz,
      pz = dx;
    const D = 13;
    return [
      this._ax + dx * D + px * 5,
      5.5,
      this._az + dz * D + pz * 5,
      this._ax,
      1.4,
      this._az,
    ];
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    this.ladies.forEach((L) => {
      const {
        body,
        head,
        armL,
        armR,
        phase,
        spd1,
        spd2,
        yawAmp,
        bodyAmp,
        armAmp,
        blinkPh,
        peerAmp,
        peer,
        _i,
      } = L;
      const t1 = this.t * spd1 + phase;
      const t2 = this.t * spd2 + phase * 1.27;
      /* Gently bias head toward next lady — feels like conversation. */
      const selfA = (_i / 4) * Math.PI * 2;
      const peerA = (peer / 4) * Math.PI * 2;
      const dAng = peerA - selfA;
      const lookPeer =
        Math.sin(this.t * 0.19 + phase * 0.8) * peerAmp * Math.sin(dAng);

      head.rotation.y = Math.sin(t1 * 1.02) * yawAmp + lookPeer;
      head.rotation.z = Math.sin(t2 * 0.55) * 0.055;
      /* Slow head tilt + rare “blink” = sharp-tipped envelope on sin¹⁴ */
      head.rotation.x =
        Math.sin(t2 * 0.42 + 0.5) * 0.07 +
        Math.pow(Math.max(0, Math.sin(this.t * 2.05 + blinkPh)), 14) * 0.11;
      body.rotation.z = Math.sin(t2 * 0.58) * bodyAmp;
      body.rotation.y = Math.sin(this.t * 0.17 + phase * 0.65) * 0.055;
      armL.rotation.x = Math.sin(t1 * 1.28 + 0.15) * armAmp;
      armR.rotation.x = Math.sin(t1 * 1.28 + 1.7) * armAmp;
      armL.rotation.z = Math.sin(t2 * 0.74 + 0.25) * 0.095;
      armR.rotation.z = -Math.sin(t2 * 0.74 + 0.25) * 0.095;
    });
  }
}
