// @ts-check
export {}; // null statement to tell VSCode we're doing a module

// recreate the picture from SVG - but don't use quadratics

let canvas = document.getElementById("canvas1");
if (!(canvas instanceof HTMLCanvasElement)) throw new Error("Canvas is not HTML Element");

let context = canvas.getContext("2d");
if (context === null) throw new Error("Context is not HTML Element");

function quadToCubic(P0: [number, number], P1: [number, number], P2: [number, number]) {
  const C1 = [P0[0] + (2 / 3) * (P1[0] - P0[0]), P0[1] + (2 / 3) * (P1[1] - P0[1])];
  const C2 = [P2[0] + (2 / 3) * (P1[0] - P2[0]), P2[1] + (2 / 3) * (P1[1] - P2[1])];

  return [C1, C2, P2];
}

let P0: [number, number] = [150, 100];

context.beginPath();
context.moveTo(...P0);

const segments: [[number, number], [number, number]][] = [
  [
    [150, 150],
    [100, 150],
  ],
  [
    [50, 150],
    [50, 100],
  ],
  [
    [50, 50],
    [100, 50],
  ],
  [
    [100, 100],
    [150, 100],
  ],
];

for (const [P1, P2] of segments) {
  const [C1, C2, end] = quadToCubic(P0, P1, P2);

  context.bezierCurveTo(C1[0], C1[1], C2[0], C2[1], end[0], end[1]);

  P0 = P2;
}

context.closePath();
context.strokeStyle = "black";
context.lineWidth = 5;
context.fillStyle = "#CCC";
context.fill();
context.stroke();
