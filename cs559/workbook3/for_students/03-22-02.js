// @ts-check
/* jshint -W069, esversion:6 */

import { draggablePoints } from "../libs/CS559/dragPoints.js";

/**
 * drawing function for box 2
 *
 * Use this UI code!
 **/

/* no need for onload - we use defer */

let canvas = document.getElementById("canvas1");
if (!(canvas instanceof HTMLCanvasElement)) throw new Error("Canvas is not HTML Element");

const cx = 150;
const cy = 150;
const r = 80;

let thePoints = Array.from({ length: 6 }, (_, i) => {
  const ang = (Math.PI * 2 * i) / 6;
  return [cx + r * Math.cos(ang), cy + r * Math.sin(ang)];
});

/**
 * the draw function - which the student will fill in - takes a
 * timestamp parameter, because it will be passed to requestAnimationFrame
 *
 * However, in most cases, you can ignore the timestamp
 *
 * @param {DOMHighResTimeStamp} timestamp
 */
function draw(timestamp) {
  const canvas = document.getElementById("canvas1");
  if (!(canvas instanceof HTMLCanvasElement)) throw new Error("Canvas is not HTML Element");
  const ctx = canvas.getContext("2d");
  if (!ctx) return;

  ctx.clearRect(0, 0, canvas.width, canvas.height);

  // draw polygon edges
  if (thePoints.length >= 2) {
    ctx.beginPath();
    ctx.moveTo(thePoints[0][0], thePoints[0][1]);
    for (let i = 1; i < thePoints.length; i++) {
      ctx.lineTo(thePoints[i][0], thePoints[i][1]);
    }
    ctx.closePath();
    ctx.stroke();
  }

  // draw points as circles (click targets)
  for (const p of thePoints) {
    ctx.beginPath();
    ctx.arc(p[0], p[1], 6, 0, Math.PI * 2);
    ctx.fill();
  }
}

draggablePoints(canvas, thePoints, draw);

// draw things when everything is ready
window.requestAnimationFrame(draw);

// 2026 Workbook
