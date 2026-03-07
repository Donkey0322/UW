// This code was written using Gemini
const canvas = document.getElementById('canvas2d');
canvas.width = canvas.clientWidth;
canvas.height = canvas.clientHeight;
const ctx = canvas.getContext('2d');

const w = canvas.width;
const h = canvas.height;

// Map Normalized Device Coordinates (-1 to 1) to Screen Pixels
// Top: (0, 0.5), Bottom Left: (-0.5, -0.5), Bottom Right: (0.5, -0.5)
const p1 = { x: w * 0.5,  y: h * 0.25 }; // 0.5 maps to 25% down from top
const p2 = { x: w * 0.25, y: h * 0.75 }; // -0.5 maps to 75% down from top
const p3 = { x: w * 0.75, y: h * 0.75 };

ctx.fillStyle = 'black';
ctx.fillRect(0, 0, w, h);

ctx.beginPath();
ctx.moveTo(p1.x, p1.y);
ctx.lineTo(p2.x, p2.y);
ctx.lineTo(p3.x, p3.y);
ctx.closePath();

ctx.fillStyle = 'yellow';
ctx.fill();
