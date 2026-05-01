// @ts-check
//
// Forbidden City — Decorations
// ============================
//
// Single canonical home for the small atmospheric props that dress the
// city without being buildings, creatures, or environment shells:
//
//   - HangingLantern / LanternRow         (lighting fixtures)
//   - IncenseBurnerObj / CeremonialDrum   (ceremonial bronze/stone props)
//   - CarpPond                            (decorative pond)
//   - PalaceFlag / WallBanner             (rippling cloth)
//   - makeCeremonialBanner                (banner factory used by people)
//   - StreetSegment / MoatBridge          (paving + bridge geometry)
//   - GardenTree / FlowerField / ShrubPatch (planting)
//   - PalacePlaque                        (engraved nameplate)

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

import {
  MAT,
  box,
  cyl,
  cone,
  sphere,
  torus,
  makeLantern,
  makeIncenseBurner,
  makeTree,
  makeStoneStreet,
  makeFlowerField,
  makeCherryTree,
  makePeachTree,
  makeWillowTree,
  makePineTree,
} from "./utils.js";

/* =========================================================================
 *  HANGING LANTERN  (single)
 * ========================================================================= */

export class HangingLantern extends GrObject {
  /** @param {{x?:number, y?:number, z?:number, name?:string}} [opts] */
  constructor({ x = 0, y = 4, z = 0, name } = {}) {
    const g = new T.Group();
    g.add(cyl(0.05, 1.8, MAT.darkWood, 0, 0.9, 0, 8));
    g.add(box(1.6, 0.06, 0.06, MAT.darkWood, 0.6, 1.85, 0));
    const swing = makeLantern();
    swing.position.set(1.2, 1.8, 0);
    g.add(swing);
    g.position.set(x, y - 1.8, z);
    super(
      name || `Hanging Palace Lantern (${x.toFixed(1)},${z.toFixed(1)})`,
      g,
    );
    this.swing = swing;
    this.flickerPhase = Math.random() * 6;
    this.flickerFreq = 4.0 + Math.random() * 2.0;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.swing.rotation.x = Math.sin(this.t * 1.2) * 0.18;
    this.swing.rotation.z = Math.cos(this.t * 1.0) * 0.13;
    // Subtle emissive flicker so the lantern feels alive at dusk.
    const mat = this.swing.userData.lanternMat;
    if (mat) {
      const base = this.swing.userData.baseEmissive;
      const flicker =
        Math.sin(this.t * this.flickerFreq + this.flickerPhase) * 0.18 +
        Math.sin(this.t * this.flickerFreq * 2.3 + this.flickerPhase * 1.7) *
          0.1;
      mat.emissiveIntensity = base + flicker;
    }
  }
}

/* =========================================================================
 *  LANTERN ROW  (a tall pole with a horizontal beam holding several
 *               lanterns spaced evenly - looks like ceremonial street
 *               decoration; cheaper than 6 separate GrObjects)
 * ========================================================================= */

export class LanternRow extends GrObject {
  /** @param {{x?:number, z?:number, length?:number, count?:number, faceY?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, length = 8, count = 4, faceY = 0, name } = {}) {
    const g = new T.Group();
    // poles at each end
    const poleH = 4.6;
    g.add(cyl(0.1, poleH, MAT.darkWood, -length / 2, poleH / 2, 0, 8));
    g.add(cyl(0.1, poleH, MAT.darkWood, length / 2, poleH / 2, 0, 8));
    // top crossbeam with carved ends
    g.add(box(length + 0.4, 0.18, 0.18, MAT.darkWood, 0, poleH - 0.1, 0));
    g.add(box(length + 0.4, 0.1, 0.32, MAT.gold, 0, poleH - 0.28, 0));
    // hanging lanterns
    const lanterns = [];
    for (let i = 0; i < count; i++) {
      const u = (i + 0.5) / count;
      const lx = -length / 2 + u * length;
      const ln = makeLantern();
      ln.position.set(lx, poleH - 0.4, 0);
      ln.scale.setScalar(0.85);
      g.add(ln);
      lanterns.push({ swing: ln, phase: i * 0.7 });
    }
    g.position.set(x, 0, z);
    g.rotation.y = faceY;
    super(name || `Lantern Row (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.lanterns = lanterns;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.lanterns.forEach(({ swing, phase }) => {
      swing.rotation.x = Math.sin(this.t * 1.2 + phase) * 0.16;
      swing.rotation.z = Math.cos(this.t * 0.95 + phase) * 0.12;
      const mat = swing.userData.lanternMat;
      if (mat) {
        const base = swing.userData.baseEmissive ?? 0.58;
        const flicker =
          Math.sin(this.t * 5.8 + phase) * 0.09 +
          Math.sin(this.t * (9.9 + phase) * 0.5 + phase * 7) * 0.07;
        mat.emissiveIntensity = base + flicker;
      }
    });
  }
}

/* =========================================================================
 *  INCENSE BURNER (with rising smoke)
 * ========================================================================= */

export class IncenseBurnerObj extends GrObject {
  /** @param {{x?:number, z?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, name } = {}) {
    const g = new T.Group();
    g.add(makeIncenseBurner());
    const smokeMat = new T.MeshStandardMaterial({
      color: "#dfd8cb",
      transparent: true,
      opacity: 0.32,
      roughness: 1.0,
    });
    const smokes = [];
    for (let i = 0; i < 8; i++) {
      const s = new T.Mesh(
        new T.SphereGeometry(0.18 + i * 0.04, 10, 8),
        smokeMat,
      );
      s.position.set(0, 1.4 + i * 0.5, 0);
      g.add(s);
      smokes.push({ mesh: s, base: 1.4 + i * 0.5, phase: i });
    }
    g.position.set(x, 0, z);
    super(name || `Bronze Incense Burner (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.smokes = smokes;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.smokes.forEach((s) => {
      s.mesh.position.y = s.base + Math.sin(this.t * 0.8 + s.phase) * 0.08;
      s.mesh.position.x = Math.sin(this.t * 1.1 + s.phase) * 0.18;
      s.mesh.position.z = Math.cos(this.t * 0.9 + s.phase) * 0.18;
      s.mesh.scale.setScalar(1 + Math.sin(this.t * 0.6 + s.phase) * 0.1);
    });
  }
}

/* =========================================================================
 *  CARP POND
 * ========================================================================= */

export class CarpPond extends GrObject {
  /** @param {{x?:number, z?:number, r?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, r = 3, name } = {}) {
    const g = new T.Group();

    const rim = new T.Mesh(new T.RingGeometry(r, r + 0.45, 36), MAT.greyStone);
    rim.rotation.x = -Math.PI / 2;
    rim.position.y = 0.21;
    g.add(rim);

    const water = new T.Mesh(new T.CircleGeometry(r, 36), MAT.water);
    water.rotation.x = -Math.PI / 2;
    water.position.y = 0.18;
    g.add(water);

    const lilies = [];
    for (let i = 0; i < 5; i++) {
      const pad = new T.Mesh(new T.CircleGeometry(0.35, 12), MAT.leaf);
      pad.rotation.x = -Math.PI / 2;
      const a = (i / 5) * Math.PI * 2;
      pad.position.set(Math.cos(a) * (r * 0.6), 0.22, Math.sin(a) * (r * 0.6));
      g.add(pad);
      lilies.push(pad);

      const flower = sphere(
        0.13,
        MAT.pink,
        pad.position.x,
        0.32,
        pad.position.z,
        8,
      );
      g.add(flower);
    }

    const carp = [];
    const carpColors = [
      MAT.orange,
      MAT.white,
      MAT.lemon,
      MAT.pink,
      MAT.deepRed,
    ];
    for (let i = 0; i < 5; i++) {
      const c = new T.Group();
      const body = new T.Mesh(new T.SphereGeometry(0.18, 12, 8), carpColors[i]);
      body.scale.set(1.6, 0.4, 0.7);
      c.add(body);
      const tail = new T.Mesh(new T.ConeGeometry(0.12, 0.25, 6), carpColors[i]);
      tail.rotation.z = Math.PI / 2;
      tail.position.x = -0.28;
      c.add(tail);
      g.add(c);
      carp.push({ mesh: c, phase: i, radius: 0.6 + i * 0.3 });
    }

    g.position.set(x, 0, z);
    super(name || `Imperial Carp Pond (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.t = 0;
    this.lilies = lilies;
    this.carp = carp;
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    this.lilies.forEach((p, i) => {
      p.position.y = 0.22 + Math.sin(this.t * 1.2 + i) * 0.02;
    });
    this.carp.forEach((c) => {
      const a = this.t * 0.8 + c.phase;
      c.mesh.position.set(Math.cos(a) * c.radius, 0.22, Math.sin(a) * c.radius);
      c.mesh.rotation.y = -a + Math.PI;
    });
  }
}

/* =========================================================================
 *  PALACE FLAG (rippling banner on a tall pole)
 * ========================================================================= */

export class PalaceFlag extends GrObject {
  /** @param {{x?:number, z?:number, height?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, height = 8, name } = {}) {
    const g = new T.Group();
    g.add(cyl(0.12, height, MAT.darkWood, 0, height / 2, 0, 10));
    g.add(sphere(0.18, MAT.gold, 0, height + 0.1, 0, 10));

    const flagGeom = new T.PlaneGeometry(2.0, 1.2, 12, 6);
    const flag = new T.Mesh(flagGeom, MAT.deepRed);
    flag.material.side = T.DoubleSide;
    flag.position.set(1.0, height - 0.6, 0);
    g.add(flag);

    g.add(torus(0.2, 0.04, MAT.gold, 1.0, height - 0.6, 0.02));

    g.position.set(x, 0, z);
    super(name || `Palace Flag (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.flag = flag;
    this.t = 0;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    const pos = this.flag.geometry.attributes.position;
    for (let i = 0; i < pos.count; i++) {
      const x = pos.getX(i);
      const amp = (x + 1.0) / 2;
      pos.setZ(i, Math.sin(this.t * 4 + x * 4) * amp * 0.18);
    }
    pos.needsUpdate = true;
    this.flag.geometry.computeVertexNormals();
  }
}

/* =========================================================================
 *  CEREMONIAL BANNER (tall vertical banner, used in procession)
 *
 *  The banner contains its own pivot so the procession can attach it to
 *  a moving carrier and the cloth ripples independently.
 * ========================================================================= */

export function makeCeremonialBanner({
  height = 3.4,
  color = MAT.deepRed,
  accent = MAT.gold,
} = {}) {
  const g = new T.Group();
  // Tall pole
  const pole = cyl(
    0.05,
    height + 0.6,
    MAT.darkWood,
    0,
    (height + 0.6) / 2,
    0,
    6,
  );
  g.add(pole);
  g.add(cone(0.12, 0.36, accent, 0, height + 0.65, 0, 8));
  // Crossbar
  g.add(box(1.0, 0.06, 0.06, MAT.darkWood, 0.5, height + 0.1, 0));
  // The cloth banner (attached to the right of the pole)
  const cloth = new T.Mesh(
    new T.PlaneGeometry(0.9, height - 0.4, 8, 14),
    color,
  );
  cloth.material.side = T.DoubleSide;
  cloth.position.set(0.5, (height - 0.4) / 2 + 0.4, 0);
  g.add(cloth);
  // Gold trim along the bottom
  g.add(box(0.9, 0.08, 0.05, accent, 0.5, 0.3, 0));
  return { group: g, cloth };
}

/* =========================================================================
 *  STONE STREET (long stone-paved palace boulevard)
 * ========================================================================= */

export class StreetSegment extends GrObject {
  /** @param {{x?:number, z?:number, length?:number, width?:number, axis?:"x"|"z", name?:string}} [opts] */
  constructor({ x = 0, z = 0, length = 30, width = 5, axis = "z", name } = {}) {
    const g = new T.Group();

    // Main paved street
    const street = makeStoneStreet({ length, width, axis });
    street.position.y = 0.06;
    g.add(street);

    // Edge tiles in slightly darker tone (curbs)
    const curbMat = MAT.greyStone;
    if (axis === "z") {
      g.add(box(0.4, 0.18, length, curbMat, width / 2 + 0.2, 0.09, 0));
      g.add(box(0.4, 0.18, length, curbMat, -width / 2 - 0.2, 0.09, 0));
    } else {
      g.add(box(length, 0.18, 0.4, curbMat, 0, 0.09, width / 2 + 0.2));
      g.add(box(length, 0.18, 0.4, curbMat, 0, 0.09, -width / 2 - 0.2));
    }

    g.position.set(x, 0, z);
    super(name || `Stone Street (${x.toFixed(1)},${z.toFixed(1)})`, g);
  }
}

/* =========================================================================
 *  MOAT BRIDGE (white-marble bridge with balustrades, gentle arc)
 * ========================================================================= */

export class MoatBridge extends GrObject {
  /** @param {{x?:number, z?:number, length?:number, width?:number, axis?:"x"|"z", name?:string}} [opts] */
  constructor({
    x = 0,
    z = 0,
    length = 10,
    width = 3.5,
    axis = "z",
    name,
  } = {}) {
    const g = new T.Group();

    // Build an arched deck out of small slabs along the long axis
    const slabCount = 18;
    const arch = 0.5;
    for (let i = 0; i < slabCount; i++) {
      const u = i / (slabCount - 1) - 0.5; // -0.5..0.5
      const y = 0.4 + Math.cos(u * Math.PI) * arch; // arch profile
      if (axis === "z") {
        g.add(
          box(
            width,
            0.18,
            length / slabCount + 0.05,
            MAT.whiteMarble,
            0,
            y,
            u * length,
          ),
        );
      } else {
        g.add(
          box(
            length / slabCount + 0.05,
            0.18,
            width,
            MAT.whiteMarble,
            u * length,
            y,
            0,
          ),
        );
      }
    }

    // Balustrades
    const railsCount = 14;
    for (let side = 0; side < 2; side++) {
      const sx = side === 0 ? 1 : -1;
      for (let i = 0; i < railsCount; i++) {
        const u = (i + 0.5) / railsCount - 0.5;
        const y = 0.4 + Math.cos(u * Math.PI) * arch;
        if (axis === "z") {
          g.add(
            box(
              0.12,
              0.7,
              0.12,
              MAT.whiteMarble,
              (sx * width) / 2,
              y + 0.45,
              u * length,
            ),
          );
        } else {
          g.add(
            box(
              0.12,
              0.7,
              0.12,
              MAT.whiteMarble,
              u * length,
              y + 0.45,
              (sx * width) / 2,
            ),
          );
        }
      }
      // Top rail
      if (axis === "z") {
        g.add(
          box(0.06, 0.06, length, MAT.whiteMarble, (sx * width) / 2, 0.95, 0),
        );
      } else {
        g.add(
          box(length, 0.06, 0.06, MAT.whiteMarble, 0, 0.95, (sx * width) / 2),
        );
      }
    }

    g.position.set(x, 0, z);
    super(name || `Marble Bridge (${x.toFixed(1)},${z.toFixed(1)})`, g);
  }
}

/* =========================================================================
 *  GARDEN TREE
 * ========================================================================= */

export class GardenTree extends GrObject {
  /** @param {{x?:number, z?:number, kind?:string, layers?:number, scale?:number, name?:string}} [opts] */
  constructor({
    x = 0,
    z = 0,
    kind = "pine",
    layers = 3,
    scale = 1,
    name,
  } = {}) {
    let g;
    if (kind === "cherry") g = makeCherryTree();
    else if (kind === "peach") g = makePeachTree();
    else if (kind === "willow") g = makeWillowTree();
    else if (kind === "pine") g = makePineTree();
    else g = makeTree({ layers });
    g.position.set(x, 0, z);
    g.scale.setScalar(scale);
    super(
      name ||
        `${kind[0].toUpperCase() + kind.slice(1)} Tree (${x.toFixed(1)},${z.toFixed(1)})`,
      g,
    );
    this.t = Math.random() * 3;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.objects[0].rotation.y = Math.sin(this.t * 0.4) * 0.04;
  }
}

/* =========================================================================
 *  FLOWER FIELD - hundreds of small swaying flowers
 * ========================================================================= */

export class FlowerField extends GrObject {
  /** @param {{x?:number, z?:number, width?:number, depth?:number, count?:number, faceY?:number, name?:string}} [opts] */
  constructor({
    x = 0,
    z = 0,
    width = 6,
    depth = 4,
    count = 100,
    faceY = 0,
    name,
  } = {}) {
    const built = makeFlowerField({
      width,
      depth,
      count,
      seed: Math.floor(x * 31 + z * 17 + 1),
    });
    built.group.position.set(x, 0.18, z);
    built.group.rotation.y = faceY;
    super(
      name || `Flower Field (${x.toFixed(1)},${z.toFixed(1)})`,
      built.group,
    );
    this.flowers = built.flowers;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.flowers.forEach(({ pivot, phase }) => {
      pivot.rotation.x = Math.sin(this.t * 1.2 + phase) * 0.12;
      pivot.rotation.z = Math.cos(this.t * 1.0 + phase) * 0.1;
    });
  }
}

/* =========================================================================
 *  PALACE PLAQUE (匾額) - dark wooden plaque with gold trim
 * ========================================================================= */

export class PalacePlaque extends GrObject {
  /** @param {{x?:number, y?:number, z?:number, width?:number, height?:number, faceY?:number, label?:string, name?:string}} [opts] */
  constructor({
    x = 0,
    y = 5,
    z = 0,
    width = 2.8,
    height = 0.7,
    faceY = 0,
    label = "御",
    name,
  } = {}) {
    const g = new T.Group();
    g.add(box(width, height, 0.16, MAT.deepRed, 0, 0, 0));
    g.add(box(width + 0.18, height + 0.18, 0.06, MAT.gold, 0, 0, 0.1));
    g.add(box(width - 0.2, height - 0.2, 0.04, MAT.darkWood, 0, 0, 0.12));
    // 4 gold corner pegs
    for (const sx of [-1, 1]) {
      for (const sy of [-1, 1]) {
        g.add(
          sphere(
            0.07,
            MAT.gold,
            sx * (width / 2 - 0.16),
            sy * (height / 2 - 0.16),
            0.16,
            8,
          ),
        );
      }
    }
    g.position.set(x, y, z);
    g.rotation.y = faceY;
    super(
      name || `Palace Plaque "${label}" (${x.toFixed(1)},${z.toFixed(1)})`,
      g,
    );
  }
}

/* =========================================================================
 *  CEREMONIAL DRUM (大鼓) - red drum with gold studs on a wooden frame
 * ========================================================================= */

export class CeremonialDrum extends GrObject {
  /** @param {{x?:number, z?:number, faceY?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, faceY = 0, name } = {}) {
    const g = new T.Group();

    // Wooden frame: two posts and a top arch
    g.add(cyl(0.1, 2.4, MAT.darkWood, -1.0, 1.2, 0, 8));
    g.add(cyl(0.1, 2.4, MAT.darkWood, 1.0, 1.2, 0, 8));
    g.add(box(2.4, 0.16, 0.16, MAT.darkWood, 0, 2.5, 0));
    // Decorative finials
    g.add(sphere(0.14, MAT.gold, -1.0, 2.55, 0, 10));
    g.add(sphere(0.14, MAT.gold, 1.0, 2.55, 0, 10));

    // Drum body (cylinder oriented along x-axis, hung between the posts)
    const drum = new T.Mesh(
      new T.CylinderGeometry(0.55, 0.55, 1.4, 24),
      MAT.cinnabar,
    );
    drum.rotation.z = Math.PI / 2;
    drum.position.set(0, 1.5, 0);
    g.add(drum);
    // Drum heads (lighter side circles)
    const headL = new T.Mesh(
      new T.CylinderGeometry(0.55, 0.55, 0.04, 24),
      MAT.ivory,
    );
    headL.rotation.z = Math.PI / 2;
    headL.position.set(-0.7, 1.5, 0);
    g.add(headL);
    const headR = headL.clone();
    headR.position.x = 0.7;
    g.add(headR);
    // Gold rivets along the drum body
    for (let i = 0; i < 12; i++) {
      const a = (i / 12) * Math.PI * 2;
      g.add(
        sphere(
          0.05,
          MAT.gold,
          0,
          1.5 + Math.cos(a) * 0.6,
          Math.sin(a) * 0.6,
          6,
        ),
      );
    }
    // Drum sticks resting in front
    const stickL = cyl(0.04, 1.0, MAT.darkWood, -0.6, 0.5, 0.7, 6);
    stickL.rotation.x = -0.3;
    g.add(stickL);
    const stickR = cyl(0.04, 1.0, MAT.darkWood, 0.6, 0.5, 0.7, 6);
    stickR.rotation.x = -0.3;
    g.add(stickR);

    g.position.set(x, 0, z);
    g.rotation.y = faceY;
    super(name || `Ceremonial Drum (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.drum = drum;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    // Pulse like a struck drum every few seconds
    const beat = Math.max(0, Math.sin(this.t * 1.2));
    this.drum.scale.set(1, 1 + beat * 0.04, 1 + beat * 0.04);
  }
}

/* =========================================================================
 *  WALL BANNER  (vertical hanging banner that ripples)
 * ========================================================================= */

export class WallBanner extends GrObject {
  /** @param {{x?:number, y?:number, z?:number, height?:number, color?:T.Material, faceY?:number, name?:string}} [opts] */
  constructor({
    x = 0,
    y = 6,
    z = 0,
    height = 4,
    color = MAT.deepRed,
    faceY = 0,
    name,
  } = {}) {
    const g = new T.Group();
    g.add(box(2.4, 0.08, 0.08, MAT.darkWood, 0, 0, 0));
    g.add(sphere(0.1, MAT.gold, -1.2, 0, 0, 8));
    g.add(sphere(0.1, MAT.gold, 1.2, 0, 0, 8));
    const cloth = new T.Mesh(new T.PlaneGeometry(1.2, height, 6, 12), color);
    cloth.material.side = T.DoubleSide;
    cloth.position.set(0, -height / 2 - 0.06, 0);
    g.add(cloth);
    // Gold fringe
    g.add(box(1.2, 0.08, 0.08, MAT.gold, 0, -height - 0.06, 0));

    g.position.set(x, y, z);
    g.rotation.y = faceY;

    super(name || `Wall Banner (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.cloth = cloth;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    const pos = this.cloth.geometry.attributes.position;
    for (let i = 0; i < pos.count; i++) {
      const y = pos.getY(i);
      pos.setZ(i, Math.sin(this.t * 2.4 + y * 1.5) * 0.12);
    }
    pos.needsUpdate = true;
    this.cloth.geometry.computeVertexNormals();
  }
}

/* =========================================================================
 *  SHRUB PATCH  — clustered low vegetation (fills empty ground)
 * ========================================================================= */

export class ShrubPatch extends GrObject {
  /**
   * @param {{ x?:number, z?:number, seed?:number, footprint?:number, count?:number, faceY?:number, name?:string }} [opts]
   */
  constructor({
    x = 0,
    z = 0,
    seed = 0xbeeff00d,
    footprint = 3.8,
    count = 32,
    faceY = 0,
    name,
  } = {}) {
    const g = new T.Group();
    let s = seed >>> 0;
    const rand = () => {
      s = (s * 1664525 + 1013904223) >>> 0;
      return s / 4294967296;
    };

    /** @type {T.Object3D[]} */
    const shrubs = [];
    for (let i = 0; i < count; i++) {
      const ang = rand() * Math.PI * 2;
      const r = footprint * Math.sqrt(rand()) * (0.4 + rand() * 0.52);
      const px = Math.cos(ang) * r;
      const pz = Math.sin(ang) * r;

      const h = 0.22 + rand() * 0.42;
      const sc = cone(
        0.16 + rand() * 0.06,
        h,
        MAT.leaf,
        px,
        h / 2,
        pz,
        5 + (i % 3),
      );
      sc.rotation.x = (rand() - 0.5) * 0.3;
      sc.rotation.z = (rand() - 0.5) * 0.45;
      g.add(sc);

      if (rand() > 0.65) {
        const dark = sphere(
          0.14 + rand() * 0.08,
          MAT.pine,
          px + (rand() - 0.5) * 0.55,
          h * 0.35,
          pz + (rand() - 0.5) * 0.55,
          10,
        );
        g.add(dark);
        shrubs.push(dark);
      }
      shrubs.push(sc);
    }

    g.position.set(x, 0.16, z);
    g.rotation.y = faceY;

    super(name || `Garden Shrub Cluster (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.shrubs = shrubs;
    this.t = rand() * 5;
    this.phase = rand() * 6;
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    this.shrubs.forEach((m, i) => {
      m.rotation.y = Math.sin(this.t * 0.95 + i * 0.3 + this.phase) * 0.12;
      m.rotation.x = Math.sin(this.t * 0.72 + i * 0.25) * 0.045;
    });
  }
}
