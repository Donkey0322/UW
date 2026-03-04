// @ts-check
/* jshint -W069, esversion:6 */

let canvas = document.getElementById("canvas1");
if (!(canvas instanceof HTMLCanvasElement)) throw new Error("Canvas is not HTML Element");

let context = canvas.getContext("2d");
if (!context) throw new Error("No 2D context");

const pts = [
  [50, 150],
  [350, 150],
  [350, 50],
  [200, 100],
  [50, 50],
];

function add(a: number[], b: number[]): [number, number] {
  return [a[0] + b[0], a[1] + b[1]];
}
function sub(a: number[], b: number[]): [number, number] {
  return [a[0] - b[0], a[1] - b[1]];
}
function mul(a: number[], s: number): [number, number] {
  return [a[0] * s, a[1] * s];
}
function dist(a: number[], b: number[]): number {
  const dx = a[0] - b[0];
  const dy = a[1] - b[1];
  return Math.hypot(dx, dy);
}
function lerp(a: number, b: number, t: number): number {
  return a + (b - a) * t;
}
function lerpPoint(a: number[], b: number[], t: number): [number, number] {
  return [lerp(a[0], b[0], t), lerp(a[1], b[1], t)];
}

function evalBezier(
  P0: number[],
  P1: number[],
  P2: number[],
  P3: number[],
  u: number
): [number, number] {
  const oneMinus = 1 - u;

  const a = oneMinus * oneMinus * oneMinus;
  const b = 3 * oneMinus * oneMinus * u;
  const c = 3 * oneMinus * u * u;
  const d = u * u * u;

  return [
    a * P0[0] + b * P1[0] + c * P2[0] + d * P3[0],
    a * P0[1] + b * P1[1] + c * P2[1] + d * P3[1],
  ];
}

// Catmull-Rom (s=0.5) segment from P1 to P2, with neighbors P0, P3
function bezierControls(
  P0: number[],
  P1: number[],
  P2: number[],
  P3: number[]
): [[number, number], [number, number], [number, number], [number, number]] {
  const B0 = P1;
  const B1 = add(P1, mul(sub(P2, P0), 1 / 6));
  const B2 = sub(P2, mul(sub(P3, P1), 1 / 6));
  const B3 = P2;
  return [
    [B0[0], B0[1]],
    [B1[0], B1[1]],
    [B2[0], B2[1]],
    [B3[0], B3[1]],
  ];
}

context.beginPath();

// start at first point
context.moveTo(pts[0][0], pts[0][1]);

// draw looped spline
const segments: [[number, number], [number, number], [number, number], [number, number]][] = [];
for (let i = 0; i < pts.length; i++) {
  const P0 = pts[(i - 1 + pts.length) % pts.length];
  const P1 = pts[i];
  const P2 = pts[(i + 1) % pts.length];
  const P3 = pts[(i + 2) % pts.length];

  const [B0, B1, B2, B3] = bezierControls(P0, P1, P2, P3);
  segments.push([B0, B1, B2, B3]);

  context.bezierCurveTo(B1[0], B1[1], B2[0], B2[1], B3[0], B3[1]);
  context.fillStyle = "red";
}

context.closePath();
context.lineWidth = 3;
context.stroke();
context.fillStyle = "red";

const SAMPLES_PER_SEG = 200;
type Sample = { p: [number, number]; s: number };
const samples: Sample[] = [];

let total = 0;
let prev = evalBezier(segments[0][0], segments[0][1], segments[0][2], segments[0][3], 0);
samples.push({ p: prev, s: 0 });

for (let i = 0; i < segments.length; i++) {
  const [P0, P1, P2, P3] = segments[i];
  for (let j = 1; j <= SAMPLES_PER_SEG; j++) {
    const u = j / SAMPLES_PER_SEG;
    const p = evalBezier(P0, P1, P2, P3, u);
    total += dist(prev, p);
    samples.push({ p, s: total });
    prev = p;
  }
}

function pointAtLength(target: number): [number, number] {
  let lo = 0;
  let hi = samples.length - 1;

  while (lo + 1 < hi) {
    const mid = (lo + hi) >> 1;
    if (samples[mid].s < target) lo = mid;
    else hi = mid;
  }

  const a = samples[lo];
  const b = samples[hi];
  const span = b.s - a.s;
  const t = span > 0 ? (target - a.s) / span : 0;
  return lerpPoint(a.p, b.p, t);
}

const N = 20;
const step = total / N;

for (let k = 0; k < N; k++) {
  const target = step * k; // 0, step, 2step, ...
  const [x, y] = pointAtLength(target);

  context.beginPath();
  context.arc(x, y, 5, 0, Math.PI * 2);
  context.fill();
}
