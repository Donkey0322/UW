// @ts-check
//
// Forbidden City — Buildings
// ==========================
//
// Single canonical home for every architectural GrObject in the scene:
//
//   - ForbiddenCity         (paved ground / foundation)
//   - BrickShaderTicker     (per-frame uniform driver for brick shader)
//   - Palace                (Hall of Supreme Harmony)
//   - SidePalace            (East/West Six Palaces)
//   - CityWalls             (perimeter wall + four gates)
//   - CornerTower           (turret atop the four corners)
//   - SidePalaceCompoundWalls (inner subdivision walls)
//   - Pagoda                (Garden Pagoda)
//   - BuddhistTempleHall    (Yuhua Pavilion-style hall)
//
// Imports are restricted to THREE, the framework, and ./utils.js — no
// inter-component dependencies.

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

import {
  MAT,
  CONSORT_COLORS,
  box,
  cyl,
  cone,
  sphere,
  torus,
  pillar,
  balustrade,
  marblePlatform,
  dragonStairs,
  makePerson,
  makeConsort,
  tiledRoof,
  pavilionRoof,
  makeBrickWall,
  makeLantern,
  makeIncenseBurner,
  tickBrickShaders,
} from "./utils.js";

/** Transparent wing mat for butterflies inside courtyard gardens */
function courtyardButterflyWing(src) {
  const m = /** @type {T.MeshStandardMaterial} */ (src.clone());
  m.transparent = true;
  m.opacity = 0.93;
  m.depthWrite = false;
  m.alphaTest = 0.04;
  return m;
}

function courtyardButterflyBody() {
  const m = MAT.black.clone();
  m.transparent = true;
  m.opacity = 0.94;
  m.depthWrite = false;
  return m;
}

/* =========================================================================
 *  BRICK SHADER TICKER
 *  Tiny GrObject whose only job is to advance the brick shader's uTime
 *  uniform once per frame. Keeps the shader self-contained without
 *  forcing the main scene file to know about it.
 * ========================================================================= */

export class BrickShaderTicker extends GrObject {
  constructor() {
    const empty = new T.Group();
    super("Brick Wall Shader Ticker", empty);
    this.t = 0;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    tickBrickShaders(this.t);
  }
}

/* =========================================================================
 *  FORBIDDEN CITY GROUND
 * ========================================================================= */

export class ForbiddenCity extends GrObject {
  /** @param {{name?:string}} [opts] */
  constructor({ name } = {}) {
    const g = new T.Group();

    g.add(box(76, 0.18, 76, MAT.warmStone, 0, 0.09, 0));
    g.add(box(36, 0.05, 38, MAT.paleStone, 0, 0.18, 4));

    for (let i = -16; i <= 16; i += 4) {
      g.add(box(2.6, 0.02, 38, MAT.paleStone, i, 0.205, 4));
    }
    for (let i = -12; i <= 18; i += 6) {
      g.add(box(36, 0.02, 0.4, MAT.greyStone, 0, 0.215, i));
    }

    g.add(box(4, 0.06, 30, MAT.whiteMarble, 0, 0.21, 4));
    for (let i = 0; i < 12; i++) {
      const stone = box(1.6, 0.02, 1.4, MAT.gold, 0, 0.245, -10 + i * 2.4);
      stone.rotation.y = (i % 2) * 0.05;
      g.add(stone);
    }

    for (const xs of [-20, 20]) {
      g.add(box(8, 0.05, 32, MAT.paleStone, xs, 0.17, 0));
    }

    for (const [px, pz] of [
      [-30, 25],
      [30, 25],
      [-30, -25],
      [30, -25],
    ]) {
      g.add(box(10, 0.06, 7, MAT.warmStone, px, 0.165, pz));
    }

    for (const [px, pz] of [
      [-30, 0],
      [30, 0],
    ]) {
      g.add(cyl(2.6, 0.05, MAT.paleStone, px, 0.17, 0, 24));
      g.add(cyl(0.6, 0.04, MAT.bronze, px, 0.2, 0, 18));
    }

    super(name || "Forbidden City Ground & Paving", g);
  }
}

/* =========================================================================
 *  HALL OF SUPREME HARMONY  (main palace - 太和殿)
 * ========================================================================= */

export class Palace extends GrObject {
  /** @param {{name?:string,x?:number,z?:number,scale?:number,main?:boolean}} [opts] */
  constructor({
    name = "Hall of Supreme Harmony (太和殿)",
    x = 0,
    z = 0,
    scale = 1,
    main = false,
  } = {}) {
    const g = new T.Group();

    /* ---- Three-tier marble platform ---- */
    const platform = marblePlatform(11.5, 8.5, main ? 3 : 1);
    g.add(platform);
    const topY = (main ? 3 : 1) * 0.45;

    if (main) {
      const balN = balustrade(11.5, 0.55);
      balN.position.set(0, topY, -4.25);
      g.add(balN);
      const balS = balustrade(11.5, 0.55);
      balS.position.set(0, topY, 4.25);
      g.add(balS);
      const balE = balustrade(8.5, 0.55);
      balE.rotation.y = Math.PI / 2;
      balE.position.set(5.75, topY, 0);
      g.add(balE);
      const balW = balustrade(8.5, 0.55);
      balW.rotation.y = Math.PI / 2;
      balW.position.set(-5.75, topY, 0);
      g.add(balW);
    }

    if (main) {
      const stair = dragonStairs(4.5, topY);
      stair.position.set(0, 0, 4.6);
      g.add(stair);
    } else {
      g.add(box(2.5, 0.18, 1.2, MAT.whiteMarble, 0, 0.55, 4.6));
    }

    /* ---- Brick-shader red palace walls ---- */
    const hallW = 9.4,
      hallH = 3.3,
      hallD = 6.4;
    const hallY = topY + hallH / 2 + 0.05;
    const hall = makeBrickWall({
      width: hallW,
      height: hallH,
      depth: hallD,
      useShader: true,
      tileX: 0.5,
      tileY: 0.6,
      tint: main ? "#ffd0b8" : "#ffffff",
    });
    hall.position.y = hallY;
    g.add(hall);

    // Lacquered wood panel grid on the front wall (vertical seams)
    for (let i = -3; i <= 3; i++) {
      g.add(
        box(
          0.06,
          hallH * 0.95,
          0.08,
          MAT.darkWood,
          i * 1.1,
          hallY,
          hallD / 2 + 0.01,
        ),
      );
    }
    for (let j = 0; j < 3; j++) {
      g.add(
        box(
          hallW * 0.85,
          0.06,
          0.08,
          MAT.darkWood,
          0,
          topY + 0.6 + j * 0.9,
          hallD / 2 + 0.01,
        ),
      );
    }

    // Side wall windows
    for (const sz of [-1, 1]) {
      for (let i = -1; i <= 1; i++) {
        const w = box(
          0.7,
          0.9,
          0.05,
          MAT.gold,
          sz * (hallW / 2 + 0.01),
          hallY + 0.2,
          i * 1.5,
        );
        w.rotation.y = Math.PI / 2;
        g.add(w);
      }
    }

    if (main) {
      g.add(
        box(
          4.6,
          0.5,
          0.18,
          MAT.gold,
          0,
          hallY + hallH / 2 - 0.1,
          hallD / 2 + 0.06,
        ),
      );
      g.add(
        box(
          2.4,
          0.55,
          0.08,
          MAT.deepRed,
          0,
          hallY + hallH / 2 + 0.45,
          hallD / 2 + 0.06,
        ),
      );
      g.add(
        box(
          2.4,
          0.45,
          0.04,
          MAT.gold,
          0,
          hallY + hallH / 2 + 0.45,
          hallD / 2 + 0.1,
        ),
      );
    }

    /* ---- Pillars ---- */
    const pillarH = hallH + 0.4;
    const pillarRows = main
      ? [-(hallD / 2) - 0.45, hallD / 2 + 0.45]
      : [hallD / 2 + 0.45];
    for (const pz of pillarRows) {
      for (let i = -3; i <= 3; i++) {
        const p = pillar(pillarH, MAT.cinnabar);
        p.position.set(i * (hallW / 7), topY + 0.05, pz);
        g.add(p);
      }
    }

    /* ---- Roof (double eave for main palace) ---- */
    const roofY = topY + hallH + 0.2;
    const lowerRoof = tiledRoof(
      hallW + 1.6,
      hallD + 1.6,
      1.55,
      main ? MAT.tileYellow : MAT.tileGreen,
      { curl: 0.6, overhang: 0.7 },
    );
    lowerRoof.position.y = roofY;
    g.add(lowerRoof);

    if (main) {
      g.add(
        box(hallW * 0.7, 0.8, hallD * 0.65, MAT.cinnabar, 0, roofY + 1.6, 0),
      );
      const upperRoof = tiledRoof(
        hallW * 0.85,
        hallD * 0.78,
        1.3,
        MAT.tileYellow,
        { curl: 0.7, overhang: 0.5 },
      );
      upperRoof.position.y = roofY + 2.0;
      g.add(upperRoof);
    }

    /* ---- Throne ---- */
    if (main) {
      const throne = new T.Group();
      throne.add(box(2.0, 0.18, 1.2, MAT.gold, 0, 0.09, 0));
      throne.add(box(1.6, 0.9, 0.4, MAT.gold, 0, 0.55, -0.4));
      throne.add(box(1.8, 0.9, 0.3, MAT.cinnabar, 0, 0.55, -0.55));
      for (let i = 0; i < 5; i++) {
        const d = new T.Mesh(new T.TorusGeometry(0.12, 0.03, 6, 12), MAT.gold);
        d.position.set(-0.5 + i * 0.25, 0.95, -0.55);
        throne.add(d);
      }
      throne.position.set(0, topY + 0.05, -1.2);
      g.add(throne);
    }

    /* ---- Bronze cranes flanking the steps ---- */
    if (main) {
      for (const sx of [-2.3, 2.3]) {
        const crane = makeBronzeCrane();
        crane.position.set(sx, topY + 0.05, 3.7);
        g.add(crane);
      }
    }

    g.position.set(x, 0, z);
    g.scale.setScalar(scale);

    super(name, g);

    this.highlighted = main;
    this._x = x;
    this._z = z;
    this._isMain = main;
    this._scale = scale;
  }

  /**
   * Cinematic 3/4 framing of the Hall of Supreme Harmony.  Camera is
   * placed off-axis to the south-east, elevated slightly above the
   * upper eave but below the dragon's orbit so the dragon arcs through
   * the upper third of the frame.  Look-at is biased upward toward
   * the throne tier (rule of thirds — palace fills the lower 2/3,
   * dragon fills the upper 1/3).
   */
  lookFromLookAt() {
    if (this._isMain) {
      return [this._x + 26, 12, this._z + 24, this._x + 2, 8, this._z - 1];
    }
    return super.lookFromLookAt();
  }
}

function makeBronzeCrane() {
  const g = new T.Group();
  g.add(cyl(0.05, 1.0, MAT.bronze, 0, 0.5, 0, 8));
  const body = new T.Mesh(new T.SphereGeometry(0.22, 14, 8), MAT.bronze);
  body.scale.set(1.4, 0.9, 0.8);
  body.position.set(0, 1.05, 0);
  g.add(body);
  const neck = cyl(0.04, 0.55, MAT.bronze, 0.16, 1.35, 0, 8);
  neck.rotation.z = -0.6;
  g.add(neck);
  g.add(sphere(0.09, MAT.bronze, 0.42, 1.55, 0, 8));
  g.add(box(0.18, 0.04, 0.04, MAT.gold, 0.55, 1.55, 0));
  return g;
}

/* =========================================================================
 *  SIDE PALACE - six themes
 * ========================================================================= */

const PALACE_THEMES = {
  yongshou: {
    name: "Yongshou Palace - Flower Garden",
    hall: MAT.deepRed,
    roof: MAT.tileGreen,
    garden: "flower",
  },
  changchun: {
    name: "Changchun Palace - Lotus Pond",
    hall: MAT.cinnabar,
    roof: MAT.tileYellow,
    garden: "lotus",
  },
  yikun: {
    name: "Yikun Palace - Peacock Yard",
    hall: MAT.deepRed,
    roof: MAT.tileDark,
    garden: "peacock",
  },
  chuxiu: {
    name: "Chuxiu Palace - Butterfly Garden",
    hall: MAT.cinnabar,
    roof: MAT.tileGreen,
    garden: "butterfly",
  },
  taiji: {
    name: "Taiji Hall - Scholar Courtyard",
    hall: MAT.deepRed,
    roof: MAT.tileYellow,
    garden: "scholar",
  },
  xianfu: {
    name: "Xianfu Palace - Lantern Courtyard",
    hall: MAT.cinnabar,
    roof: MAT.tileDark,
    garden: "lantern",
  },
};

export class SidePalace extends GrObject {
  /** @param {{theme?:string, x?:number, z?:number, faceY?:number, name?:string}} [opts] */
  constructor({ theme = "yongshou", x = 0, z = 0, faceY = 0, name } = {}) {
    const T_ = PALACE_THEMES[theme] || PALACE_THEMES.yongshou;
    const g = new T.Group();

    g.add(box(8.4, 0.28, 5.6, MAT.warmStone, 0, 0.14, 0));
    // shader-driven brick hall walls (matches city walls)
    const hall = makeBrickWall({
      width: 7.4,
      height: 2.2,
      depth: 4.6,
      useShader: true,
      tint: "#ffd0b8",
    });
    hall.position.y = 1.4;
    g.add(hall);

    // pillars front & back
    for (let i = -2; i <= 2; i++) {
      const p1 = pillar(2.1, MAT.cinnabar);
      p1.position.set(i * 1.2, 0.28, -2.4);
      g.add(p1);
      const p2 = pillar(2.1, MAT.cinnabar);
      p2.position.set(i * 1.2, 0.28, 2.4);
      g.add(p2);
    }

    // door + windows + plaque
    g.add(box(2.0, 1.7, 0.15, MAT.darkWood, 0, 1.15, -2.32));
    g.add(box(0.8, 0.9, 0.05, MAT.gold, -2.2, 1.35, -2.32));
    g.add(box(0.8, 0.9, 0.05, MAT.gold, 2.2, 1.35, -2.32));
    g.add(box(2.6, 0.45, 0.08, MAT.gold, 0, 2.35, -2.36));

    // roof
    const roof = tiledRoof(8.4, 5.6, 1.1, T_.roof, {
      curl: 0.5,
      overhang: 0.5,
    });
    roof.position.y = 2.55;
    g.add(roof);

    // hanging lanterns under roof corners
    const lanterns = [];
    for (const [lx, lz] of [
      [-3.6, -2.6],
      [3.6, -2.6],
    ]) {
      const ln = makeLantern();
      ln.position.set(lx, 3.0, lz);
      g.add(ln);
      lanterns.push(ln);
    }

    // 5 consorts in front of hall - each with layered robes + hair bun
    const npcs = [];
    for (let i = 0; i < 5; i++) {
      const outerColor =
        CONSORT_COLORS[(i + theme.length) % CONSORT_COLORS.length];
      const innerColor =
        CONSORT_COLORS[(i + 3 + theme.length) % CONSORT_COLORS.length];
      const lady = makeConsort({
        outer: outerColor,
        inner: innerColor,
        sash: MAT.gold,
        scale: 0.95,
      });
      lady.group.position.set(-3 + i * 1.4, 0.28, 3.4);
      // Slight idle pose offsets so the row doesn't look identical
      lady.group.rotation.y = (i - 2) * 0.18;
      g.add(lady.group);
      npcs.push({ ...lady, phase: i * 0.6 });
    }

    // Garden / decoration based on theme
    const animatedExtras = makeGarden(g, T_.garden);

    g.position.set(x, 0, z);
    g.rotation.y = faceY;

    super(name || T_.name, g);

    this.npcs = npcs;
    this.lanterns = lanterns;
    this.extras = animatedExtras;
    this.t = Math.random() * 8;
    this._wx = x;
    this._wz = z;
    this._faceY = faceY;
  }

  stepWorld(delta) {
    this.t += delta / 1000;

    this.npcs.forEach(({ body, head, armL, armR, phase }) => {
      // Subtle head turn left/right + idle body sway
      if (head) head.rotation.y = Math.sin(this.t * 1.1 + phase) * 0.35;
      if (body) body.rotation.z = Math.sin(this.t * 0.7 + phase) * 0.04;
      // Hand gestures: arms swing slightly in opposing directions
      if (armL) armL.rotation.x = Math.sin(this.t * 0.9 + phase) * 0.18;
      if (armR) armR.rotation.x = Math.sin(this.t * 0.9 + phase + 1.4) * 0.18;
    });

    this.lanterns.forEach((ln, i) => {
      ln.rotation.x = Math.sin(this.t * 0.9 + i) * 0.12;
      ln.rotation.z = Math.cos(this.t * 0.7 + i) * 0.1;
    });

    if (this.extras) this.extras.update(this.t);
  }

  /**
   * Orbit-camera placement in front of the courtyard façade instead of bbox
   * shot from above the roof crest.
   */
  lookFromLookAt() {
    const wx = this._wx;
    const wz = this._wz;
    const fy = this._faceY;
    const fx = Math.sin(fy); // façade outward / local +Z mapped to world
    const fz = Math.cos(fy);
    const eyeDx = fx * 16 + fz * 7;
    const eyeDz = fz * 16 - fx * 7;
    return [wx + eyeDx, 5.9, wz + eyeDz, wx + fx * 2.8, 1.95, wz + fz * 2.8];
  }
}

function makeGarden(parent, theme) {
  switch (theme) {
    case "flower":
      return makeFlowerGarden(parent);
    case "lotus":
      return makeLotusPond(parent);
    case "peacock":
      return makePeacockYard(parent);
    case "butterfly":
      return makeButterflyGarden(parent);
    case "scholar":
      return makeScholarCourtyard(parent);
    case "lantern":
      return makeLanternCourtyard(parent);
    default:
      return null;
  }
}

function makeFlowerGarden(parent) {
  const flowers = [];
  // Trees
  for (let i = 0; i < 3; i++) {
    const tr = new T.Group();
    tr.add(cyl(0.13, 1.2, MAT.darkWood, 0, 0.6, 0, 8));
    tr.add(sphere(0.6, MAT.leaf, 0, 1.5, 0, 12));
    for (let f = 0; f < 5; f++) {
      tr.add(
        sphere(
          0.1,
          MAT.pink,
          Math.sin(f * 1.3) * 0.5,
          1.5 + Math.cos(f * 0.7) * 0.3,
          Math.cos(f * 1.1) * 0.5,
          8,
        ),
      );
    }
    tr.position.set(-3 + i * 3, 0.3, 4.5);
    parent.add(tr);
    flowers.push(tr);
  }
  // Flower bed
  for (let i = 0; i < 16; i++) {
    const f = new T.Group();
    f.add(cyl(0.03, 0.5, MAT.leaf, 0, 0.25, 0, 6));
    const head = sphere(
      0.16,
      [MAT.lemon, MAT.orange, MAT.rose, MAT.purple][i % 4],
      0,
      0.55,
      0,
      10,
    );
    f.add(head);
    f.position.set(-3.5 + (i % 8) * 1.0, 0.3, 3.4 + Math.floor(i / 8) * 0.9);
    parent.add(f);
    flowers.push(f);
  }
  return {
    update(t) {
      flowers.forEach((f, i) => {
        f.rotation.z = Math.sin(t * 1.2 + i * 0.3) * 0.06;
      });
    },
  };
}

function makeLotusPond(parent) {
  const pond = new T.Mesh(
    new T.CylinderGeometry(2.6, 2.6, 0.05, 36),
    MAT.water,
  );
  pond.position.set(0, 0.32, 4.7);
  pond.scale.z = 0.6;
  parent.add(pond);

  const lotuses = [];
  for (let i = 0; i < 9; i++) {
    const lp = new T.Group();
    const pad = new T.Mesh(new T.CircleGeometry(0.35, 12), MAT.leaf);
    pad.rotation.x = -Math.PI / 2;
    pad.position.y = 0.36;
    lp.add(pad);
    const flower = sphere(0.14, MAT.pink, 0, 0.45, 0, 10);
    lp.add(flower);
    const angle = (i / 9) * Math.PI * 2;
    lp.position.set(Math.cos(angle) * 1.5, 0, 4.7 + Math.sin(angle) * 0.85);
    parent.add(lp);
    lotuses.push(lp);
  }

  const fish = [];
  for (let i = 0; i < 4; i++) {
    const f = new T.Group();
    const body = sphere(
      0.13,
      [MAT.orange, MAT.lemon, MAT.white, MAT.pink][i],
      0,
      0,
      0,
      8,
    );
    body.scale.set(1.6, 0.4, 0.7);
    f.add(body);
    const tail = cone(0.08, 0.18, MAT.orange, -0.2, 0, 0, 6);
    tail.rotation.z = Math.PI / 2;
    f.add(tail);
    f.position.y = 0.36;
    parent.add(f);
    fish.push(f);
  }

  return {
    update(t) {
      lotuses.forEach((lp, i) => {
        lp.position.y = Math.sin(t * 1.3 + i) * 0.04;
      });
      fish.forEach((f, i) => {
        const a = t * 0.7 + i * 1.6;
        f.position.set(Math.cos(a) * 1.6, 0.36, 4.7 + Math.sin(a) * 0.7);
        f.rotation.y = -a + Math.PI / 2;
      });
    },
  };
}

function makePeacockYard(parent) {
  const peacock = new T.Group();
  const body = sphere(0.32, MAT.indigo, 0, 0.6, 0, 14);
  body.scale.set(1.0, 1.2, 1.5);
  peacock.add(body);
  const neck = cyl(0.08, 0.55, MAT.indigo, 0, 0.95, -0.1, 8);
  neck.rotation.x = -0.3;
  peacock.add(neck);
  peacock.add(sphere(0.16, MAT.indigo, 0, 1.25, -0.25, 10));
  peacock.add(box(0.05, 0.18, 0.05, MAT.lemon, 0, 1.4, -0.25));
  peacock.add(cone(0.05, 0.15, MAT.gold, 0, 1.22, -0.4, 6));
  const fan = new T.Group();
  fan.position.set(0, 0.6, 0.2);
  const feathers = [];
  for (let i = 0; i < 11; i++) {
    const f = box(0.04, 1.4, 0.06, MAT.emerald, 0, 0.7, 0);
    f.rotation.x = -Math.PI / 6;
    f.rotation.z = (i - 5) * 0.18;
    const eye = sphere(0.07, MAT.gold, 0, 1.3, 0.1, 8);
    f.add(eye);
    fan.add(f);
    feathers.push(f);
  }
  peacock.add(fan);
  for (const sx of [-0.1, 0.1]) {
    peacock.add(cyl(0.04, 0.4, MAT.bronze, sx, 0.2, 0, 6));
  }
  peacock.position.set(0, 0.3, 4.4);
  parent.add(peacock);

  // Garden plants around
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * Math.PI * 2;
    const sh = new T.Group();
    sh.add(sphere(0.4, MAT.leaf, 0, 0.4, 0, 12));
    sh.position.set(Math.cos(a) * 2.5, 0.3, 4.4 + Math.sin(a) * 1.2);
    parent.add(sh);
  }

  return {
    update(t) {
      peacock.rotation.y = Math.sin(t * 0.6) * 0.5;
      feathers.forEach((f, i) => {
        f.rotation.z = (i - 5) * 0.18 + Math.sin(t * 0.8 + i) * 0.05;
      });
    },
  };
}

function makeButterflyGarden(parent) {
  let seedBf = 0x8e817b71;
  const rand = () => {
    seedBf = (seedBf * 1664525 + 1013904223) >>> 0;
    return seedBf / 4294967296;
  };

  const trees = [];
  for (let i = 0; i < 3; i++) {
    const tr = new T.Group();
    tr.add(cyl(0.12, 1.4, MAT.darkWood, 0, 0.7, 0, 8));
    tr.add(sphere(0.7, MAT.pink, 0, 1.7, 0, 14));
    tr.position.set(
      -3 + i * 3 + (rand() - 0.5) * 0.5,
      0.28 + (rand() - 0.5) * 0.12,
      4.0 + (rand() - 0.5) * 0.55,
    );
    parent.add(tr);
    trees.push(tr);
  }

  const petals = [];
  for (let i = 0; i < 24; i++) {
    const pk = MAT.pink.clone();
    pk.transparent = true;
    pk.opacity = 0.92;
    pk.depthWrite = false;
    const p = new T.Mesh(new T.PlaneGeometry(0.1, 0.1), pk);
    p.material.side = T.DoubleSide;
    p.renderOrder = 56;
    p.position.set(-4 + rand() * 8, 0.35 + rand() * 2.35, 3.4 + rand() * 1.45);
    p.rotation.set(rand() * Math.PI, rand() * Math.PI, rand() * Math.PI);
    parent.add(p);
    petals.push({
      mesh: p,
      fallSpeed: 0.15 + rand() * 0.075,
      respawnY: 2.92 + ((i % 5) / 7) * 0.92,
      xJ: -3.5 + ((i % 7) / 9) * 7.8,
      zBase: 3.42 + (((i >> 4) % 3) / 4) * 1.62,
      phaseDrift: i * 0.11,
    });
  }

  const RO = 65;
  const butterflies = [];
  for (let i = 0; i < 6; i++) {
    const b = new T.Group();
    const bd = new T.Mesh(
      new T.BoxGeometry(0.04, 0.04, 0.14),
      courtyardButterflyBody(),
    );
    bd.renderOrder = RO;
    b.add(bd);
    const wm = courtyardButterflyWing([MAT.lemon, MAT.purple, MAT.rose][i % 3]);
    const wGeo = new T.PlaneGeometry(0.28, 0.34);
    const wL = new T.Mesh(wGeo, wm);
    wL.position.x = -0.14;
    wL.material.side = T.DoubleSide;
    wL.renderOrder = RO + 1;
    const wR = new T.Mesh(wGeo, wm);
    wR.position.x = 0.14;
    wR.material.side = T.DoubleSide;
    wR.renderOrder = RO + 1;
    b.add(wL, wR);
    parent.add(b);
    const hSpread = 0.52 + ((i % 12) / 11) * 0.62;
    butterflies.push({
      body: b,
      wL,
      wR,
      phase: i * 0.5,
      baseH: 2.0 + (i % 4) * 0.07,
      hSpread,
    });
  }

  return {
    update(t) {
      trees.forEach((tr, i) => {
        tr.rotation.y = Math.sin(t * 0.5 + i) * 0.05;
      });
      petals.forEach((pe) => {
        pe.mesh.position.y -= pe.fallSpeed * 0.04;
        pe.mesh.position.x +=
          Math.sin(t + pe.phaseDrift + pe.mesh.position.y) * 0.008;
        pe.mesh.rotation.z += 0.01;
        if (pe.mesh.position.y < 0.32) {
          pe.mesh.position.y = pe.respawnY;
          pe.mesh.position.x = pe.xJ;
          pe.mesh.position.z = pe.zBase;
        }
      });
      butterflies.forEach((bf) => {
        const a = t * 0.9 + bf.phase;
        const bob = Math.sin(t * 1.88 + bf.phase) * 0.32;
        bf.body.position.set(
          Math.cos(a) * (2 + Math.sin(t + bf.phase) * 0.28),
          bf.baseH + bf.hSpread * 0.32 + bob,
          4.05 + Math.sin(a) * (1.08 + Math.cos(t + bf.phase) * 0.28),
        );
        bf.body.rotation.y = -a + Math.PI / 2;
        const flap = Math.sin(t * 18 + bf.phase) * 0.7;
        bf.wL.rotation.y = flap;
        bf.wR.rotation.y = -flap;
      });
    },
  };
}

function makeScholarCourtyard(parent) {
  // Stone tablets, brushes, ink, scrolls in the courtyard
  const tablets = [];
  for (let i = 0; i < 4; i++) {
    const tab = new T.Group();
    tab.add(box(0.5, 1.4, 0.12, MAT.greyStone, 0, 0.8, 0));
    tab.add(box(0.6, 0.18, 0.16, MAT.darkWood, 0, 0.06, 0));
    tab.position.set(-2.5 + i * 1.6, 0.3, 4.3);
    parent.add(tab);
    tablets.push(tab);
  }
  // Writing tables w/ scrolls
  for (let i = 0; i < 2; i++) {
    const tbl = new T.Group();
    tbl.add(box(1.5, 0.5, 0.7, MAT.darkWood, 0, 0.25, 0));
    tbl.add(box(1.5, 0.06, 0.7, MAT.gold, 0, 0.55, 0));
    tbl.add(cyl(0.06, 0.6, MAT.ivory, -0.5, 0.65, 0, 12));
    tbl.add(cyl(0.06, 0.6, MAT.ivory, 0.0, 0.65, 0, 12));
    tbl.add(cyl(0.06, 0.6, MAT.ivory, 0.5, 0.65, 0, 12));
    tbl.position.set(-1.5 + i * 3.0, 0.3, 5.5);
    parent.add(tbl);
  }
  // Pine "bonsai" plants
  const pines = [];
  for (let i = 0; i < 3; i++) {
    const p = new T.Group();
    p.add(cyl(0.06, 0.4, MAT.darkWood, 0, 0.2, 0, 6));
    p.add(sphere(0.3, MAT.pine, 0, 0.55, 0, 10));
    p.position.set(-2.0 + i * 2.0, 0.3, 6.6);
    parent.add(p);
    pines.push(p);
  }
  return {
    update(t) {
      tablets.forEach(
        (tb, i) => (tb.rotation.y = Math.sin(t * 0.4 + i) * 0.04),
      );
      pines.forEach((p, i) => (p.rotation.y = Math.sin(t * 0.6 + i) * 0.06));
    },
  };
}

function makeLanternCourtyard(parent) {
  // Many hanging lanterns on a grid
  const lanterns = [];
  for (let r = 0; r < 3; r++) {
    for (let c = 0; c < 5; c++) {
      const ln = makeLantern();
      ln.scale.setScalar(0.7);
      ln.position.set(-3 + c * 1.5, 3.2, 3.5 + r * 1.4);
      parent.add(ln);
      lanterns.push({ swing: ln, phase: r * 0.5 + c * 0.3 });
    }
  }
  // Lantern-stand crossbeams overhead
  for (let r = 0; r < 3; r++) {
    parent.add(box(8, 0.06, 0.06, MAT.darkWood, 0, 3.6, 3.5 + r * 1.4));
  }
  // 4 vertical posts
  for (const sx of [-3.6, 3.6]) {
    for (const sz of [3.0, 6.0]) {
      parent.add(cyl(0.1, 4, MAT.darkWood, sx, 2, sz, 8));
    }
  }
  return {
    update(t) {
      lanterns.forEach(({ swing, phase }) => {
        swing.rotation.x = Math.sin(t * 1.2 + phase) * 0.18;
        swing.rotation.z = Math.cos(t * 0.95 + phase) * 0.14;
      });
    },
  };
}

/* =========================================================================
 *  CITY WALLS + FOUR GATES
 * ========================================================================= */

export class CityWalls extends GrObject {
  /** @param {{size?:number, name?:string}} [opts] */
  constructor({ size = 76, name } = {}) {
    const g = new T.Group();
    const half = size / 2;
    const wallH = 6.0;
    const wallT = 2.6;

    /* Four wall segments use the GLSL brick shader so the masonry is
     * generated per-fragment with mortar lines + per-brick variation
     * + scene-aware Lambert lighting.  See ./brickWall.vs / .fs.    */
    const buildWall = (length, axis) => {
      const wall =
        axis === "z"
          ? makeBrickWall({
              width: wallT,
              height: wallH,
              depth: length,
              useShader: true,
            })
          : makeBrickWall({
              width: length,
              height: wallH,
              depth: wallT,
              useShader: true,
            });
      return wall;
    };

    const wallS = buildWall(size, "x");
    wallS.position.set(0, wallH / 2, -half);
    g.add(wallS);
    const wallN = buildWall(size, "x");
    wallN.position.set(0, wallH / 2, half);
    g.add(wallN);
    const wallE = buildWall(size, "z");
    wallE.position.set(half, wallH / 2, 0);
    g.add(wallE);
    const wallW = buildWall(size, "z");
    wallW.position.set(-half, wallH / 2, 0);
    g.add(wallW);

    for (const sz of [-1, 1]) {
      g.add(
        box(
          size + 0.6,
          0.4,
          wallT + 1.0,
          MAT.tileGreen,
          0,
          wallH + 0.2,
          sz * half,
        ),
      );
      for (let i = -half + 1.0; i <= half; i += 2.0) {
        g.add(
          box(
            0.6,
            0.45,
            0.4,
            MAT.cinnabar,
            i,
            wallH + 0.45,
            sz * (half - wallT / 2 + 0.05),
          ),
        );
      }
    }
    for (const sx of [-1, 1]) {
      g.add(
        box(
          wallT + 1.0,
          0.4,
          size + 0.6,
          MAT.tileGreen,
          sx * half,
          wallH + 0.2,
          0,
        ),
      );
      for (let i = -half + 1.0; i <= half; i += 2.0) {
        g.add(
          box(
            0.4,
            0.45,
            0.6,
            MAT.cinnabar,
            sx * (half - wallT / 2 + 0.05),
            wallH + 0.45,
            i,
          ),
        );
      }
    }

    /* Decorative panel detailing along the wall (vertical seams + plinths). */
    for (let i = -half + 6; i < half; i += 6) {
      g.add(
        box(0.18, wallH * 0.92, wallT + 0.08, MAT.deepRed, i, wallH / 2, -half),
      );
      g.add(
        box(0.18, wallH * 0.92, wallT + 0.08, MAT.deepRed, i, wallH / 2, half),
      );
      g.add(
        box(wallT + 0.08, wallH * 0.92, 0.18, MAT.deepRed, -half, wallH / 2, i),
      );
      g.add(
        box(wallT + 0.08, wallH * 0.92, 0.18, MAT.deepRed, half, wallH / 2, i),
      );
    }
    for (const sz of [-1, 1]) {
      g.add(
        box(size + 0.4, 0.5, wallT + 0.4, MAT.greyStone, 0, 0.25, sz * half),
      );
    }
    for (const sx of [-1, 1]) {
      g.add(
        box(wallT + 0.4, 0.5, size + 0.4, MAT.greyStone, sx * half, 0.25, 0),
      );
    }

    /* Four gates — taller, ornate, with double-eave roof and arched tunnel. */
    const gateData = [
      { x: 0, z: -half, rot: 0, label: "South Gate (午門)" },
      { x: 0, z: half, rot: Math.PI, label: "North Gate (神武門)" },
      { x: -half, z: 0, rot: Math.PI / 2, label: "West Gate (西華門)" },
      { x: half, z: 0, rot: -Math.PI / 2, label: "East Gate (東華門)" },
    ];

    gateData.forEach(({ x, z, rot, label }) => {
      const gate = new T.Group();

      const base = makeBrickWall({
        width: 9,
        height: wallH + 0.4,
        depth: wallT + 1.6,
        useShader: true,
        tint: "#cc6750",
      });
      base.position.y = (wallH + 0.4) / 2;
      gate.add(base);

      gate.add(box(2.4, 3.5, wallT + 1.7, MAT.black, 0, 1.75, 0));
      for (let i = -1; i <= 1; i++) {
        const stone = box(
          0.7,
          0.4,
          0.4,
          MAT.warmStone,
          i * 0.7,
          3.45,
          wallT / 2 + 0.85,
        );
        stone.rotation.z = i * 0.15;
        gate.add(stone);
      }

      gate.add(box(11, 0.5, wallT + 2.6, MAT.tileGreen, 0, wallH + 0.65, 0));

      const roof1 = tiledRoof(11, wallT + 2.6, 1.4, MAT.tileYellow, {
        curl: 0.6,
        overhang: 0.6,
      });
      roof1.position.y = wallH + 0.9;
      gate.add(roof1);
      gate.add(box(8, 1.2, wallT + 1.5, MAT.cinnabar, 0, wallH + 2.1, 0));
      const roof2 = tiledRoof(8, wallT + 1.8, 1.1, MAT.tileYellow, {
        curl: 0.7,
        overhang: 0.5,
      });
      roof2.position.y = wallH + 2.7;
      gate.add(roof2);

      gate.add(
        box(2.6, 0.7, 0.12, MAT.gold, 0, wallH * 0.65, wallT / 2 + 0.85),
      );

      gate.userData.label = label;
      gate.position.set(x, 0, z);
      gate.rotation.y = rot;
      g.add(gate);
    });

    super(name || "City Walls and Four Gates", g);
  }
}

/* =========================================================================
 *  CORNER TOWER (more ornate than before)
 * ========================================================================= */

export class CornerTower extends GrObject {
  /** @param {{x?:number, z?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, name } = {}) {
    const g = new T.Group();

    g.add(box(6.2, 0.5, 6.2, MAT.greyStone, 0, 0.25, 0));

    const body = makeBrickWall({
      width: 5,
      height: 5.4,
      depth: 5,
      useShader: true,
    });
    body.position.y = 2.7 + 0.5;
    g.add(body);

    for (const sx of [-1, 1]) {
      for (const sz of [-1, 1]) {
        const p = pillar(5.4, MAT.deepRed);
        p.position.set(sx * 2.2, 0.5, sz * 2.2);
        g.add(p);
      }
    }

    const r1 = tiledRoof(7.2, 7.2, 1.4, MAT.tileGreen, {
      curl: 0.7,
      overhang: 0.7,
    });
    r1.position.y = 5.9;
    g.add(r1);
    g.add(box(5.6, 0.9, 5.6, MAT.cinnabar, 0, 6.7, 0));

    const r2 = tiledRoof(5.8, 5.8, 1.1, MAT.tileGreen, {
      curl: 0.7,
      overhang: 0.5,
    });
    r2.position.y = 7.2;
    g.add(r2);
    g.add(box(4.0, 0.7, 4.0, MAT.cinnabar, 0, 7.85, 0));

    const r3 = tiledRoof(4.2, 4.2, 0.9, MAT.tileYellow, {
      curl: 0.7,
      overhang: 0.4,
    });
    r3.position.y = 8.3;
    g.add(r3);

    g.add(cyl(0.18, 1.0, MAT.gold, 0, 9.3, 0, 8));
    g.add(sphere(0.25, MAT.gold, 0, 9.9, 0, 12));
    g.add(cone(0.18, 0.6, MAT.gold, 0, 10.3, 0, 6));

    const decorLantern = new T.Group();
    decorLantern.add(cyl(0.025, 0.45, MAT.gold, 0, -0.22, 0, 6));
    const body2 = sphere(0.2, MAT.lanternRed, 0, -0.6, 0, 12);
    body2.scale.y = 0.85;
    decorLantern.add(body2);
    decorLantern.position.set(3.0, 5.9, 3.0);
    g.add(decorLantern);

    g.position.set(x, 0, z);
    super(name || `Elegant Corner Tower (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.t = Math.random() * 5;
    this.lantern = decorLantern;
    this._tx = x;
    this._tz = z;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.lantern.rotation.x = Math.sin(this.t * 1.0) * 0.18;
    this.lantern.rotation.z = Math.cos(this.t * 1.2) * 0.16;
  }

  /** Frames the stacked roofs from slightly outside toward the city centre. */
  lookFromLookAt() {
    const x = this._tx,
      z = this._tz;
    const len = Math.hypot(x, z) || 1;
    const ux = -x / len;
    const uz = -z / len;
    const px = -uz * 14;
    const pz = ux * 14;
    return [
      x + ux * 32 + px,
      19,
      z + uz * 32 + pz,
      x + ux * 4 + px * 0.2,
      9,
      z + uz * 4 + pz * 0.2,
    ];
  }
}

/* =========================================================================
 *  SIDE PALACE COMPOUND WALLS
 *  Inner compound subdivision around the East/West Six Palaces.
 * ========================================================================= */

export class SidePalaceCompoundWalls extends GrObject {
  /** @param {{side?:"east"|"west", x?:number, name?:string}} [opts] */
  constructor({ side = "east", x = 22, name } = {}) {
    const g = new T.Group();

    const zMin = -22,
      zMax = 22;
    const wallH = 2.6;
    const wallT = 0.5;
    const sgn = side === "east" ? 1 : -1;
    const outerX = sgn * 5.6;
    const innerX = -sgn * 5.6;

    const buildSegment = (w, d) => {
      const segGroup = new T.Group();
      const wall = makeBrickWall({
        width: w,
        height: wallH,
        depth: d,
        useShader: true,
      });
      wall.position.y = wallH / 2;
      segGroup.add(wall);
      segGroup.add(
        box(w + 0.1, 0.25, d + 0.5, MAT.tileGreen, 0, wallH + 0.1, 0),
      );
      segGroup.add(box(w + 0.05, 0.25, d + 0.2, MAT.greyStone, 0, 0.12, 0));
      return segGroup;
    };

    const outerLen = zMax - zMin;
    const outer = buildSegment(wallT, outerLen);
    outer.position.set(outerX, 0, (zMin + zMax) / 2);
    g.add(outer);

    const crossZs = [-22, -10, 6, 22];
    crossZs.forEach((cz) => {
      const wallEndX = innerX + sgn * 1.6;
      const wallSpan = Math.abs(outerX - wallEndX);
      const wallCenterX = (outerX + wallEndX) / 2;
      const seg = buildSegment(wallSpan, wallT);
      seg.position.set(wallCenterX, 0, cz);
      g.add(seg);

      const post = new T.Group();
      post.add(cyl(0.22, wallH + 0.4, MAT.deepRed, 0, (wallH + 0.4) / 2, 0, 8));
      post.add(cone(0.25, 0.5, MAT.gold, 0, wallH + 0.7, 0, 6));
      post.position.set(innerX + sgn * 1.0, 0, cz);
      g.add(post);

      const gateRoof = tiledRoof(2.0, 1.4, 0.5, MAT.tileYellow, {
        curl: 0.5,
        overhang: 0.3,
      });
      gateRoof.position.set(innerX + sgn * 0.4, wallH + 0.4, cz);
      g.add(gateRoof);
    });

    crossZs.forEach((cz) => {
      const lant = new T.Group();
      lant.add(cyl(0.025, 0.3, MAT.gold, 0, -0.15, 0, 6));
      const body = sphere(0.18, MAT.lanternRed, 0, -0.45, 0, 12);
      body.scale.y = 0.85;
      lant.add(body);
      lant.add(cyl(0.06, 0.05, MAT.gold, 0, -0.55, 0, 8));
      lant.position.set(innerX + sgn * 0.4, wallH + 0.55, cz);
      g.add(lant);
    });

    g.position.set(x, 0, 0);
    super(
      name || `${side === "east" ? "East" : "West"} Six Palaces Compound Walls`,
      g,
    );
  }
}

/* =========================================================================
 *  BUDDHIST HALL  (山寺佛堂) — small mountain-roof pavilion + altar Buddha
 * ========================================================================= */

export class BuddhistTempleHall extends GrObject {
  /** @param {{ x?:number, z?:number, faceY?:number, scale?:number, name?:string }} [opts] */
  constructor({ x = 0, z = 0, faceY = 0, scale = 1, name } = {}) {
    const g = new T.Group();

    g.add(box(6.8, 0.28, 5.8, MAT.warmStone, 0, 0.14, 0));
    g.add(box(6.6, 0.24, 5.6, MAT.greyStone, 0, 0.42, 0));

    const wall = makeBrickWall({
      width: 5.2,
      height: 1.95,
      depth: 4.0,
      mat: MAT.brickDeep,
      tileX: 0.45,
      tileY: 0.55,
    });
    wall.position.set(0, 1.5, -0.2);
    g.add(wall);

    g.add(box(3.8, 0.32, 0.12, MAT.gold, 0, 0.94, -2.1));
    g.add(box(1.95, 1.72, 0.15, MAT.darkWood, 0, 1.35, -2.12));

    const roof = pavilionRoof(6.8, 5.9, 0.92, MAT.tileYellow, {
      curl: 0.76,
      overhang: 0.48,
      eaveDip: 0.12,
    });
    roof.position.y = 2.55;
    g.add(roof);
    g.add(box(6.32, 0.12, 0.16, MAT.gold, 0, roof.position.y + 0.92, -2.4));

    g.add(box(3.8, 0.06, 1.05, MAT.whiteMarble, 0, 0.7, -0.3));
    const burnerL = makeIncenseBurner();
    burnerL.scale.setScalar(0.92);
    burnerL.position.set(-1.05, 0.72, -0.2);
    g.add(burnerL);

    const burnerR = makeIncenseBurner();
    burnerR.scale.setScalar(0.88);
    burnerR.position.set(1.08, 0.72, -0.2);
    g.add(burnerR);

    /* Miniature seated Buddha silhouette (golden torso + halo disc). */
    const buddha = new T.Group();
    buddha.add(sphere(0.55, MAT.gold, 0, 1.06, -0.4, 16));
    const robe = cyl(0.42, 0.55, MAT.cinnabar, 0, 0.28, -0.15, 12);
    buddha.add(robe);
    buddha.add(cyl(0.14, 0.22, MAT.gold, 0, 0.88, -0.3, 8));
    const halo = torus(0.46, 0.05, MAT.gold, 0, 1.45, -0.35);
    halo.rotation.x = Math.PI / 2;
    buddha.add(halo);
    buddha.scale.setScalar(1.08);
    buddha.position.set(0, 0.92, -0.82);
    g.add(buddha);

    g.position.set(x, 0, z);
    g.rotation.y = faceY;
    g.scale.setScalar(scale);

    super(name || `Mountain Buddhist Hall (山寺佛堂)`, g);
    this._cx = x;
    this._cz = z;
    this._fy = faceY;
  }

  lookFromLookAt() {
    const fy = this._fy;
    const fx = Math.sin(fy);
    const fz = Math.cos(fy);
    const wx = this._cx;
    const wz = this._cz;
    return [
      wx - fx * 15 + fz * 6,
      4.85,
      wz - fz * 15 - fx * 6,
      wx + fx * 5,
      2.05,
      wz + fz * 5,
    ];
  }
}

/* =========================================================================
 *  PAGODA TOWER  (寶塔)
 *  Multi-tier square pagoda — narrowing tiers with curled tile roofs and
 *  swinging fenglings (small bronze bells) at every corner. A tall gilded
 *  spire / 刹 caps the top. The bells gently swing in the wind, the only
 *  animated element.
 * ========================================================================= */

export class Pagoda extends GrObject {
  /** @param {{x?:number, z?:number, tiers?:number, faceY?:number, scale?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, tiers = 6, faceY = 0, scale = 1, name } = {}) {
    const g = new T.Group();

    const baseW = 5.4;
    g.add(box(baseW + 0.6, 0.18, baseW + 0.6, MAT.warmStone, 0, 0.09, 0));
    g.add(box(baseW, 0.32, baseW, MAT.greyStone, 0, 0.34, 0));
    g.add(box(1.2, 1.2, 0.08, MAT.darkWood, 0, 0.6, baseW / 2 + 0.04));
    g.add(box(0.3, 0.2, 0.04, MAT.gold, 0, 1.1, baseW / 2 + 0.07));

    /** @type {T.Group[]} */
    const bellGroups = [];

    let y = 0.5;
    for (let i = 0; i < tiers; i++) {
      const w = 4.6 - i * 0.45;
      const h = 1.1 - i * 0.05;

      g.add(box(w, h, w, MAT.cinnabar, 0, y + h / 2, 0));
      for (let s = 0; s < 4; s++) {
        const ang = (s * Math.PI) / 2;
        const wx = Math.cos(ang) * (w / 2 + 0.012);
        const wz = Math.sin(ang) * (w / 2 + 0.012);
        const win = box(0.42, h * 0.45, 0.04, MAT.gold, wx, y + h * 0.55, wz);
        win.rotation.y = -ang;
        g.add(win);
        const innerWin = box(
          0.3,
          h * 0.34,
          0.025,
          MAT.darkWood,
          Math.cos(ang) * (w / 2 + 0.022),
          y + h * 0.55,
          Math.sin(ang) * (w / 2 + 0.022),
        );
        innerWin.rotation.y = -ang;
        g.add(innerWin);
      }

      const roofY = y + h;
      const roofMesh = pavilionRoof(w + 1.6, w + 1.6, 0.55, MAT.tileGreen, {
        curl: 0.85,
        overhang: 0.55,
        eaveDip: 0.14,
      });
      roofMesh.position.y = roofY + 0.03;
      g.add(roofMesh);
      g.add(box((w + 0.4) * 0.55, 0.1, 0.1, MAT.ridgeGold, 0, roofY + 0.55, 0));

      const cornerOffset = (w + 1.4) / 2;
      const bellY = roofY + 0.05;
      for (const sx of [-1, 1])
        for (const sz of [-1, 1]) {
          const bg = new T.Group();
          bg.position.set(sx * cornerOffset, bellY, sz * cornerOffset);
          bg.add(cyl(0.005, 0.18, MAT.darkWood, 0, -0.09, 0, 4));
          bg.add(sphere(0.07, MAT.gold, 0, -0.22, 0, 6));
          g.add(bg);
          bellGroups.push(bg);
        }

      y = roofY + 0.1;
    }

    /* Top spire / 刹: stacked rings + sphere + flame finial. */
    g.add(cyl(0.18, 0.4, MAT.gold, 0, y + 0.2, 0, 8));
    for (let i = 0; i < 4; i++) {
      g.add(torus(0.18 - i * 0.025, 0.04, MAT.gold, 0, y + 0.45 + i * 0.18, 0));
    }
    g.add(cyl(0.05, 1.1, MAT.gold, 0, y + 1.55, 0, 6));
    g.add(sphere(0.18, MAT.deepRed, 0, y + 2.2, 0, 12));
    g.add(cyl(0.04, 0.36, MAT.gold, 0, y + 2.45, 0, 6));
    g.add(cone(0.07, 0.3, MAT.gold, 0, y + 2.78, 0, 6));

    g.position.set(x, 0, z);
    g.rotation.y = faceY;
    g.scale.setScalar(scale);

    super(name || `Imperial Pagoda Tower (寶塔)`, g);
    this.bells = bellGroups;
    this.t = Math.random() * 5;
    this._cx = x;
    this._cz = z;
    this._height = (y + 2.78) * scale;
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    this.bells.forEach((bell, i) => {
      bell.rotation.x = Math.sin(this.t * 1.6 + i * 0.4) * 0.18;
      bell.rotation.z = Math.cos(this.t * 1.4 + i * 0.5) * 0.14;
    });
  }

  /** Cinematic three-quarter view looking up at the spire. */
  lookFromLookAt() {
    const cx = this._cx,
      cz = this._cz;
    const h = this._height;
    return [cx + 24, h * 0.65 + 6, cz + 22, cx, h * 0.45, cz];
  }
}
