// In Class Activity 3: Cubic Curve Practice
//
// Student: Yun-Chen Lee
// Student: NetID: ylee965
// AI Use Disclosure:
//

const maybeCanvasElement = document.getElementById("myCanvas");
if (!(maybeCanvasElement instanceof HTMLCanvasElement)) {
  throw new Error("Canvas element #myCanvas not found");
}
const canvasElement = /** @type {HTMLCanvasElement} */ (maybeCanvasElement);

/** @type {CanvasRenderingContext2D} */
const ctx = /** @type {CanvasRenderingContext2D} */ (
  canvasElement.getContext("2d")
);
if (!ctx) {
  throw new Error("2D canvas context not available");
}

// Defining a set of points...
const points = [
  [100, 350],
  [100, 100],
  [150, 50],
  [200, 100],
  [250, 50],
  [300, 100],
  [350, 50],
  [400, 100],
  [450, 50],
  [500, 100],
  [500, 350],
];

// connect the dots
const last = points.length - 1;
ctx.beginPath();
ctx.moveTo(...points[last]);
points.forEach((p) => {
  ctx.lineTo(...p);
});
ctx.stroke();

// draw dots at the points
points.forEach((p) => {
  ctx.beginPath();
  ctx.arc(...p, 5, 0, Math.PI * 2);
  ctx.fill();
});

// Student Code After this...
const tension = 0.0;

// helper vector functions
function add(vector1, vector2) {
  return [vector1[0] + vector2[0], vector1[1] + vector2[1]];
}
function sub(vector1, vector2) {
  return [vector1[0] - vector2[0], vector1[1] - vector2[1]];
}
function mul(vector, scale) {
  return [vector[0] * scale, vector[1] * scale];
}
function lerp(start, end, t) {
  return [
    start[0] + (end[0] - start[0]) * t,
    start[1] + (end[1] - start[1]) * t,
  ];
}

function cardinalTangent(points, i) {
  const k = (1 - tension) / 2;

  const prev = points[(i - 1 + points.length) % points.length];
  const next = points[(i + 1) % points.length];

  return mul(sub(next, prev), k);
}

function hermiteToBezier(p0, p1, m0, m1) {
  return [p0, add(p0, mul(m0, 1 / 3)), sub(p1, mul(m1, 1 / 3)), p1];
}

function splitCubicBezier(bez, t) {
  const [p0, p1, p2, p3] = bez;

  const p01 = lerp(p0, p1, t);
  const p12 = lerp(p1, p2, t);
  const p23 = lerp(p2, p3, t);

  const p012 = lerp(p01, p12, t);
  const p123 = lerp(p12, p23, t);

  const p0123 = lerp(p012, p123, t);

  const left = [p0, p01, p012, p0123];
  const right = [p0123, p123, p23, p3];

  return [left, right];
}

function drawBezier(bez, color) {
  ctx.save();
  ctx.strokeStyle = color;
  ctx.lineWidth = 3;
  ctx.beginPath();
  ctx.moveTo(bez[0][0], bez[0][1]);
  ctx.bezierCurveTo(
    bez[1][0],
    bez[1][1],
    bez[2][0],
    bez[2][1],
    bez[3][0],
    bez[3][1],
  );
  ctx.stroke();
  ctx.restore();
}

const colors = ["#d32f2f", "#1976d2"];
let colorIdx = 0;

const bezierSegments = [];
for (let i = 0; i < points.length; i++) {
  const p0 = points[i];
  const p1 = points[(i + 1) % points.length];
  const m0 = cardinalTangent(points, i);
  const m1 = cardinalTangent(points, (i + 1) % points.length);
  bezierSegments.push(hermiteToBezier(p0, p1, m0, m1));
}

for (const segment of bezierSegments) {
  const [left, right] = splitCubicBezier(segment, 0.5);
  drawBezier(left, colors[colorIdx % colors.length]);
  colorIdx++;
  drawBezier(right, colors[colorIdx % colors.length]);
  colorIdx++;
}
