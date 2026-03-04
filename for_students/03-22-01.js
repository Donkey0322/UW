/**
 * CS559 Spring 2023 Example Solution
 * Written by CS559 course staff
 */

// @ts-check
/* jshint -W069, esversion:6 */

import { runCanvas } from "../libs/CS559/runCanvas.js";

/* no need for onload - we use defer */

/* note how the draw function takes two arguments: the canvas and the time */
/* note that this is DIFFERENT than what we need for requestAnimationFrame */

/**
 * These parameter specifications are used by the type checker to find bugs!
 * @param {HTMLCanvasElement} canvas
 * @param {Number} time
 */
function myDraw(canvas, time) {
  // student should fill this in
  const ctx = canvas.getContext("2d");
  if (!ctx) return;

  // clear
  ctx.clearRect(0, 0, canvas.width, canvas.height);

  // put origin at center
  ctx.save();
  ctx.translate(canvas.width / 2, canvas.height / 2);

  const angle = time * Math.PI;
  ctx.rotate(angle);

  ctx.beginPath();
  ctx.rect(-60, -20, 120, 40);
  ctx.stroke();

  ctx.beginPath();
  ctx.moveTo(60, 0);
  ctx.lineTo(85, 0);
  ctx.lineTo(75, -8);
  ctx.moveTo(85, 0);
  ctx.lineTo(75, 8);
  ctx.stroke();

  ctx.restore();
}

// note - we can pass "runCanvas" either the name of the canvas, or the canvas element
runCanvas("canvas1", myDraw, 0, true, 0, 2, 0.02);

// 2026 Workbook
