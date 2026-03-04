import type { Context, Point, EvalFn } from "./type.ts";
import { wrapParam, norm } from "./util.js";
import { thePoints } from "./constant.js";
import { Arc } from "./arc.js";

interface Tie {
  spacing: number;
  length: number;
  width: number;
}

export interface Rail {
  spacing: number; // sampling density for the rails
  offset: number; // offset from the center line to the rails
  width: number; // width of the rails
  tie: Tie; // rail tie properties
}

export function drawControlPoints(ctx: Context) {
  ctx.fillStyle = "black";
  for (const pt of thePoints) {
    ctx.beginPath();
    ctx.arc(pt[0], pt[1], 5, 0, Math.PI * 2);
    ctx.fill();
  }
}

export function drawTrack(ctx: Context, evalFn: EvalFn) {
  const n = thePoints.length;
  if (n < 4) return;

  ctx.strokeStyle = "black";
  ctx.lineWidth = 3;

  ctx.beginPath();
  const stepsPerSeg = 40;

  for (let i = 0; i < n; i++) {
    for (let j = 0; j <= stepsPerSeg; j++) {
      const t = i + j / stepsPerSeg;
      const { pos } = evalFn(t);
      if (i === 0 && j === 0) ctx.moveTo(pos[0], pos[1]);
      else ctx.lineTo(pos[0], pos[1]);
    }
  }

  ctx.closePath();
  ctx.stroke();
}

export function drawCar(ctx: Context, arc: Arc, tCenter: number, color: string, evalFn: EvalFn) {
  const n = thePoints.length;
  if (n < 4) return;

  // ---- sizing ----
  const bodyLength = 44;
  const bodyWidth = 20;

  const truckHalf = bodyLength * 0.25; // distance from center to each truck (in pixels-ish)
  const wheelR = 4;
  const truckWidth = bodyWidth * 0.55;

  // approximate: dt that corresponds to truckHalf distance
  const dtTruck = arc.dtFromDistance(truckHalf);
  // truck parameters
  const tFront = wrapParam(tCenter + dtTruck);
  const tRear = wrapParam(tCenter - dtTruck);

  const front = evalFn(tFront).pos;
  const rear = evalFn(tRear).pos;

  // car frame direction = rear -> front
  const dx = front[0] - rear[0];
  const dy = front[1] - rear[1];
  const angle = Math.atan2(dy, dx);

  // car center = midpoint of trucks
  const cx = (front[0] + rear[0]) / 2;
  const cy = (front[1] + rear[1]) / 2;

  // local axes
  const cosA = Math.cos(angle);
  const sinA = Math.sin(angle);
  const normal: Point = [-sinA, cosA]; // left normal

  // truck centers in world coords (use the evaluated positions for best curvature behavior)
  const truckFront: Point = front;
  const truckRear: Point = rear;

  function drawTruck(center: Point) {
    // wheel positions: +/- normal * truckWidth
    const wl: Point = [center[0] + normal[0] * truckWidth, center[1] + normal[1] * truckWidth];
    const wr: Point = [center[0] - normal[0] * truckWidth, center[1] - normal[1] * truckWidth];

    ctx.strokeStyle = "#222";
    ctx.lineWidth = 3;
    ctx.beginPath();
    ctx.moveTo(wl[0], wl[1]);
    ctx.lineTo(wr[0], wr[1]);
    ctx.stroke();

    // wheels
    ctx.fillStyle = "#111";
    ctx.beginPath();
    ctx.arc(wl[0], wl[1], wheelR, 0, Math.PI * 2);
    ctx.arc(wr[0], wr[1], wheelR, 0, Math.PI * 2);
    ctx.fill();
  }

  // ---- draw body ----
  ctx.save();
  ctx.translate(cx, cy);
  ctx.rotate(angle);

  ctx.fillStyle = color;
  ctx.fillRect(-bodyLength / 2, -bodyWidth / 2, bodyLength, bodyWidth);

  // small roof detail
  ctx.fillStyle = "rgba(255,255,255,0.25)";
  ctx.fillRect(-bodyLength * 0.2, -bodyWidth * 0.45, bodyLength * 0.4, bodyWidth * 0.2);

  ctx.restore();

  drawTruck(truckFront);
  drawTruck(truckRear);

  ctx.strokeStyle = "rgba(0,0,0,0.35)";
  ctx.lineWidth = 2;
  ctx.beginPath();
  ctx.moveTo(truckRear[0], truckRear[1]);
  ctx.lineTo(truckFront[0], truckFront[1]);
  ctx.stroke();
}

export function drawFront(ctx: Context, arc: Arc, tCenter: number, evalFn: EvalFn) {
  const dtTruck = arc.dtFromDistance(44 * 0.25);
  const tFront = wrapParam(tCenter + dtTruck);
  const tRear = wrapParam(tCenter - dtTruck);

  const front = evalFn(tFront).pos;
  const rear = evalFn(tRear).pos;

  const angle = Math.atan2(front[1] - rear[1], front[0] - rear[0]);

  const cx = (front[0] + rear[0]) / 2;
  const cy = (front[1] + rear[1]) / 2;

  ctx.save();
  ctx.translate(cx, cy);
  ctx.rotate(angle);

  ctx.fillStyle = "yellow";
  ctx.beginPath();
  ctx.arc(22, 0, 4, 0, Math.PI * 2);
  ctx.fill();

  ctx.restore();
}

export function drawMultipleCars(
  ctx: Context,
  arc: Arc,
  param: number,
  useArc: boolean,
  evalFn: (t: number) => { pos: Point; tan: Point }
) {
  const n = thePoints.length;
  if (n < 4) return;

  const numCars = 4;
  const carSpacingPx = 55;
  const colors = ["red", "#cc3333", "#aa3333", "#883333"];

  if (useArc) {
    const sHead = arc.sliderToArcS(param);
    for (let k = 0; k < numCars; k++) {
      const s = sHead - k * carSpacingPx;
      const t = arc.tAtWrappedArcLength(s);
      drawCar(ctx, arc, t, colors[k % colors.length], evalFn);
      if (k === 0) {
        drawFront(ctx, arc, t, evalFn);
      }
    }
  } else {
    const dt = arc.dtFromDistance(carSpacingPx);
    const tHead = param % n;
    for (let k = 0; k < numCars; k++) {
      const t = (tHead - k * dt + n * 1000) % n;
      drawCar(ctx, arc, t, colors[k % colors.length], evalFn);
      if (k === 0) drawFront(ctx, arc, t, evalFn);
    }
  }
}

export function drawRailTies(ctx: Context, arc: Arc, tie: Tie, evalFn: EvalFn) {
  const n = thePoints.length;
  if (n < 4) return;

  ctx.save();
  ctx.strokeStyle = "#444";
  ctx.lineWidth = tie.width;
  ctx.lineCap = "round";

  // start from s=0, draw a rail tie every spacing
  for (let s = 0; s < arc.totalLength; s += tie.spacing) {
    const t = arc.tAtWrappedArcLength(s) % n;

    const { pos, tan } = evalFn(t);
    const L = norm(tan);
    if (L === 0) continue;

    const nx: number = -tan[1] / L;
    const ny: number = tan[0] / L;

    const x1 = pos[0] - nx * tie.length;
    const y1 = pos[1] - ny * tie.length;
    const x2 = pos[0] + nx * tie.length;
    const y2 = pos[1] + ny * tie.length;

    ctx.beginPath();
    ctx.moveTo(x1, y1);
    ctx.lineTo(x2, y2);
    ctx.stroke();
  }

  ctx.restore();
}

export function drawParallelRails(ctx: Context, arc: Arc, rail: Rail, evalFn: EvalFn) {
  const n = thePoints.length;
  if (n < 4) return;

  const leftPts: Point[] = [];
  const rightPts: Point[] = [];

  for (let s = 0; s <= arc.totalLength; s += rail.spacing) {
    const t = arc.tAtWrappedArcLength(s) % n;
    const { pos, tan } = evalFn(t);

    const L = Math.hypot(tan[0], tan[1]);
    if (L === 0) continue;

    const nx = -tan[1] / L;
    const ny = tan[0] / L;

    leftPts.push([pos[0] + nx * rail.offset, pos[1] + ny * rail.offset]);
    rightPts.push([pos[0] - nx * rail.offset, pos[1] - ny * rail.offset]);
  }

  if (leftPts.length > 0) leftPts.push(leftPts[0]);
  if (rightPts.length > 0) rightPts.push(rightPts[0]);

  ctx.save();
  ctx.strokeStyle = "#222";
  ctx.lineWidth = rail.width;
  ctx.lineJoin = "round";
  ctx.lineCap = "round";

  // draw left rail
  ctx.beginPath();
  ctx.moveTo(leftPts[0][0], leftPts[0][1]);
  for (let i = 1; i < leftPts.length; i++) ctx.lineTo(leftPts[i][0], leftPts[i][1]);
  ctx.stroke();

  // draw right rail
  ctx.beginPath();
  ctx.moveTo(rightPts[0][0], rightPts[0][1]);
  for (let i = 1; i < rightPts.length; i++) ctx.lineTo(rightPts[i][0], rightPts[i][1]);
  ctx.stroke();

  ctx.restore();
}
