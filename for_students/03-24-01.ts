/*jshint esversion: 6 */
// @ts-check
// these two things are the main UI code for the train
// students learned about them in last week's workbook

// @ts-ignore
import { draggablePoints } from "../libs/CS559/dragPoints.js";
// @ts-ignore
import { RunCanvas } from "../libs/CS559/runCanvas.js";

// this is a utility that adds a checkbox to the page
// useful for turning features on and off
// @ts-ignore
import { makeCheckbox } from "../libs/CS559/inputHelpers.js";

import type { Point } from "./03-24-01/type.js";

import {
  drawControlPoints,
  drawTrack,
  drawMultipleCars,
  drawRailTies,
  drawParallelRails,
  type Rail,
} from "./03-24-01/drawer.js";
import { Arc } from "./03-24-01/arc.js";
import { spawnSmoke, updateSmoke, drawSmoke } from "./03-24-01/smoke.js";
import { thePoints } from "./03-24-01/constant.js";
import { drawTrees } from "./03-24-01/scene.js";

function catmullRom(P0: Point, P1: Point, P2: Point, P3: Point, u: number): Point {
  const u2 = u * u;
  const u3 = u2 * u;

  const x =
    0.5 *
    (2 * P1[0] +
      (-P0[0] + P2[0]) * u +
      (2 * P0[0] - 5 * P1[0] + 4 * P2[0] - P3[0]) * u2 +
      (-P0[0] + 3 * P1[0] - 3 * P2[0] + P3[0]) * u3);

  const y =
    0.5 *
    (2 * P1[1] +
      (-P0[1] + P2[1]) * u +
      (2 * P0[1] - 5 * P1[1] + 4 * P2[1] - P3[1]) * u2 +
      (-P0[1] + 3 * P1[1] - 3 * P2[1] + P3[1]) * u3);

  return [x, y];
}

function catmullRomTangent(P0: Point, P1: Point, P2: Point, P3: Point, u: number): Point {
  const u2 = u * u;

  const x =
    0.5 *
    (-P0[0] +
      P2[0] +
      2 * (2 * P0[0] - 5 * P1[0] + 4 * P2[0] - P3[0]) * u +
      3 * (-P0[0] + 3 * P1[0] - 3 * P2[0] + P3[0]) * u2);

  const y =
    0.5 *
    (-P0[1] +
      P2[1] +
      2 * (2 * P0[1] - 5 * P1[1] + 4 * P2[1] - P3[1]) * u +
      3 * (-P0[1] + 3 * P1[1] - 3 * P2[1] + P3[1]) * u2);

  return [x, y];
}

/**
 * Global parameter t in [0,n) where n = #points.
 * Segment i is between point i and i+1, with local u in [0,1).
 */
function evalTrack(t: number): { pos: Point; tan: Point } {
  const n = thePoints.length;
  const seg = ((Math.floor(t) % n) + n) % n;
  const u = t - Math.floor(t);

  const P0 = thePoints[(seg - 1 + n) % n];
  const P1 = thePoints[seg % n];
  const P2 = thePoints[(seg + 1) % n];
  const P3 = thePoints[(seg + 2) % n];

  return {
    pos: catmullRom(P0, P1, P2, P3, u),
    tan: catmullRomTangent(P0, P1, P2, P3, u),
  };
}

function bsplinePosTan(t: number): { pos: Point; tan: Point } {
  const n = thePoints.length;
  if (n < 4) {
    return evalTrack(t);
  }

  const seg = ((Math.floor(t) % n) + n) % n;
  const u = t - Math.floor(t);

  const P0 = thePoints[(seg + 0) % n];
  const P1 = thePoints[(seg + 1) % n];
  const P2 = thePoints[(seg + 2) % n];
  const P3 = thePoints[(seg + 3) % n];

  const u2 = u * u;
  const u3 = u2 * u;

  // basis
  const b0 = ((1 - u) * (1 - u) * (1 - u)) / 6;
  const b1 = (3 * u3 - 6 * u2 + 4) / 6;
  const b2 = (-3 * u3 + 3 * u2 + 3 * u + 1) / 6;
  const b3 = u3 / 6;

  // derivative basis
  const db0 = -((1 - u) * (1 - u)) / 2;
  const db1 = (3 * u2 - 4 * u) / 2;
  const db2 = (-3 * u2 + 2 * u + 1) / 2;
  const db3 = u2 / 2;

  const pos: Point = [
    b0 * P0[0] + b1 * P1[0] + b2 * P2[0] + b3 * P3[0],
    b0 * P0[1] + b1 * P1[1] + b2 * P2[1] + b3 * P3[1],
  ];

  const tan: Point = [
    db0 * P0[0] + db1 * P1[0] + db2 * P2[0] + db3 * P3[0],
    db0 * P0[1] + db1 * P1[1] + db2 * P2[1] + db3 * P3[1],
  ];

  return { pos, tan };
}

const rail: Rail = {
  spacing: 8,
  offset: 7,
  width: 3,
  tie: {
    spacing: 35,
    length: 10,
    width: 4,
  },
};
let lastBSpline = false;

const arc = new Arc(thePoints);

/**
 * Draw function - this is the meat of the operation
 *
 * It's the main thing that needs to be changed
 *
 * @param {HTMLCanvasElement} canvas
 * @param {number} param
 */
function draw(canvas: HTMLCanvasElement, param: number) {
  const ctx = canvas.getContext("2d");
  if (!ctx) return;

  ctx.clearRect(0, 0, canvas.width, canvas.height);

  const simpleTrack =
    (document.getElementById("check-simple-track") as HTMLInputElement | null)?.checked ?? false;
  const useArc =
    (document.getElementById("check-arc-length") as HTMLInputElement | null)?.checked ?? false;
  const useBSpline =
    (document.getElementById("check-bspline") as HTMLInputElement | null)?.checked ?? false;

  if (useBSpline !== lastBSpline) {
    arc.markDirty();
    lastBSpline = useBSpline;
  }

  const evalFn = (tt: number) => (useBSpline ? bsplinePosTan(tt) : evalTrack(tt));

  let t = param;
  if (useArc) {
    arc.ensure(evalFn);
    if (arc.totalLength > 0) {
      t = arc.sliderToArcT(param);
    }
  }

  // draw scene
  ctx.fillStyle = "#9ad57d";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawTrees(ctx, arc, evalFn);

  if (!simpleTrack) {
    drawParallelRails(ctx, arc, rail, evalFn);
    drawRailTies(ctx, arc, rail.tie, evalFn);
  } else {
    drawTrack(ctx, evalFn);
  }

  drawMultipleCars(ctx, arc, param, useArc, evalFn);

  // smoke
  const engine = evalFn(t);
  spawnSmoke(engine.pos[0], engine.pos[1] - 10);
  updateSmoke();
  drawSmoke(ctx);

  drawControlPoints(ctx);
}

/**
 * Initialization code - sets up the UI and start the train
 */
const canvas = document.getElementById("canvas1") as HTMLCanvasElement;
if (!(canvas instanceof HTMLCanvasElement)) throw new Error("Canvas missing");

// we need the slider for the draw function, but we need the draw function
// to create the slider - so create a variable and we'll change it later
let slider!: HTMLInputElement;

function wrapDraw() {
  // points may be dragged updated, so mark dirty
  arc.markDirty();
  // do modular arithmetic since the end of the track should be the beginning
  draw(canvas, Number(slider.value) % thePoints.length);
}

// create a UI
const runcanvas = new RunCanvas(canvas, wrapDraw);
// now we can connect the draw function correctly
slider = runcanvas.range;

// note: if you add these features, uncomment the lines for the checkboxes
// in your code, you can test if the checkbox is checked by something like:
// document.getElementById("check-simple-track").checked
// in your drawing code
// WARNING: makeCheckbox adds a "check-" to the id of the checkboxes
//
// lines to uncomment to make checkboxes
const simpleTrack = makeCheckbox("simple-track");
simpleTrack.addEventListener("change", wrapDraw);
const arcLength = makeCheckbox("arc-length");
arcLength.addEventListener("change", wrapDraw);
arcLength.checked = true;
const bspline = makeCheckbox("bspline");
bspline.addEventListener("change", wrapDraw);

function setNumPoints() {
  runcanvas.setupSlider(0, thePoints.length, 0.05);
  arc.markDirty();
}

setNumPoints();
runcanvas.setValue(0);

// add the point dragging UI
draggablePoints(canvas, thePoints as unknown as number[][], wrapDraw, 10, setNumPoints);
