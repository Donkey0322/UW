// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";
import * as InputHelpers from "CS559/inputHelpers.js";

/*
 * Define your 3 objects here. If the objects fit inside +/- 1,
 * the world code below will place them nicely.
 * Otherwise, you need to modify the world code below to make the
 * world bigger and space the objects out differently.
 */

class Object1 extends GrObject {
  constructor() {
    let geom = new T.BufferGeometry();
    const vertices = new Float32Array([
      -0.8,
      0,
      -0.8,
      0.0,
      0,
      -0.8,
      -0.4,
      0.8,
      -0.2, // triangle 1
      0.0,
      0,
      -0.8,
      0.8,
      0,
      -0.8,
      0.4,
      0.8,
      -0.2, // triangle 2
      -0.4,
      0.8,
      -0.2,
      0.4,
      0.8,
      -0.2,
      0.0,
      0,
      0.8, // triangle 3
    ]);

    const colors = new Float32Array([
      1,
      0,
      0,
      1,
      0,
      0,
      1,
      0,
      0, // red
      0,
      1,
      0,
      0,
      1,
      0,
      0,
      1,
      0, // green
      0,
      0,
      1,
      0,
      0,
      1,
      0,
      0,
      1, // blue
    ]);

    geom.setAttribute("position", new T.BufferAttribute(vertices, 3));
    geom.setAttribute("color", new T.BufferAttribute(colors, 3));
    geom.computeVertexNormals();

    let mat = new T.MeshStandardMaterial({
      vertexColors: true,
      side: T.DoubleSide,
    });

    let mesh = new T.Mesh(geom, mat);
    super("Object1", mesh);
  }
}

class Object2 extends GrObject {
  constructor() {
    let geom = new T.BufferGeometry();

    const vertices = new Float32Array([
      -0.9,
      1.0,
      0.0, // 0
      -0.2,
      1.9,
      0.0, // 1
      0.5,
      1.0,
      0.0, // 2
      -0.2,
      0.1,
      0.0, // 3
      0.95,
      1.5,
      0.0, // 4
    ]);

    const indices = [0, 1, 2, 0, 2, 3, 2, 1, 4];

    // per-vertex colors for smooth interpolation
    const colors = new Float32Array([
      1,
      0,
      0, // red
      0,
      1,
      0, // green
      0,
      0,
      1, // blue
      1,
      1,
      0, // yellow
      1,
      0,
      1, // magenta
    ]);

    geom.setAttribute("position", new T.BufferAttribute(vertices, 3));
    geom.setAttribute("color", new T.BufferAttribute(colors, 3));
    geom.setIndex(indices);
    geom.computeVertexNormals();

    let mat = new T.MeshStandardMaterial({
      vertexColors: true,
      side: T.DoubleSide,
    });

    let mesh = new T.Mesh(geom, mat);
    super("Object2", mesh);
  }
}

class Object3 extends GrObject {
  constructor() {
    let geom = new T.BufferGeometry();

    const vertices = new Float32Array([
      -1.0,
      0.0,
      -0.6, // 0
      -0.3,
      0.4,
      -0.2, // 1
      -1.0,
      0.0,
      0.6, // 2
      -0.3,
      0.4,
      0.2, // 3
      0.4,
      0.0,
      -0.2, // 4
      0.4,
      0.0,
      0.2, // 5
      1.0,
      -0.3,
      0.0, // 6
    ]);

    const indices = [0, 1, 2, 2, 1, 3, 1, 4, 3, 3, 4, 5, 4, 6, 5];

    geom.setAttribute("position", new T.BufferAttribute(vertices, 3));
    geom.setIndex(indices);
    geom.computeVertexNormals();

    let mat = new T.MeshStandardMaterial({
      color: "lightgreen",
      roughness: 0.4,
      metalness: 0.0,
      side: T.DoubleSide,
    });

    let mesh = new T.Mesh(geom, mat);
    super("Object3", mesh);
  }
}

// translate an object in the X direction
function shift(grobj, x) {
  grobj.objects.forEach((element) => {
    element.translateX(x);
  });
  return grobj;
}

// Set the Object's Y rotate
function roty(grobj, ry) {
  grobj.objects.forEach((element) => {
    element.rotation.y = ry;
  });
  return grobj;
}

/*
 * The world making code here assumes the objects are +/- 1
 * and have a single mesh as their THREE objects.
 * If you don't follow this convention, you will need to modify
 * the code below.
 * The code is a little funky because it is designed to work for
 * a variety of demos.
 */
let mydiv = document.getElementById("div1");

let box = InputHelpers.makeBoxDiv({ width: mydiv ? 640 : 820 }, mydiv);
if (!mydiv) {
  InputHelpers.makeBreak();
}
InputHelpers.makeHead("Three Different Objects", box);

let world = new GrWorld({ width: mydiv ? 600 : 800, where: box });
let tt = shift(new Object1(), -3);
world.add(tt);

let t2 = shift(new Object2(), 0);
world.add(t2);

let t3 = shift(new Object3(), 3);
world.add(t3);

let div = InputHelpers.makeBoxDiv({}, box);

let sl = new InputHelpers.LabelSlider("ry", { min: -2, max: 2, where: div });

InputHelpers.makeBreak(box);

sl.oninput = function (evt) {
  let v = sl.value();
  roty(tt, v);
  roty(t2, v);
  roty(t3, v);
};

world.go();

// 2026 Workbook
