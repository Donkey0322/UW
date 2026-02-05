// JavaScript file to be filled in by the student for Box 4-2
// we'll give you something to get started...

// you should start by getting the canvas, then draw whatever you want!
// Be sure to use the Canvas drawing API, not SVG!

const canvas = document.getElementById("canvas1");
const ctx = canvas.getContext("2d");

// 背景
ctx.fillStyle = "black";
ctx.fillRect(0, 0, 500, 500);

// 頭部
ctx.beginPath();
ctx.arc(250, 180, 70, 0, Math.PI * 2);
ctx.fillStyle = "#f2c9ac";
ctx.fill();

// 頭巾（藍色）
ctx.beginPath();
ctx.arc(250, 170, 75, Math.PI, 0);
ctx.fillStyle = "#4a6fa5";
ctx.fill();

// 頭巾垂下來的布
ctx.fillRect(310, 170, 35, 140);

// 身體
ctx.beginPath();
ctx.moveTo(200, 260);
ctx.lineTo(300, 260);
ctx.lineTo(350, 420);
ctx.lineTo(150, 420);
ctx.closePath();
ctx.fillStyle = "#8b6b4f";
ctx.fill();

// 眼睛（側臉）
ctx.beginPath();
ctx.arc(270, 170, 5, 0, Math.PI * 2);
ctx.fillStyle = "black";
ctx.fill();

// 鼻子
ctx.beginPath();
ctx.moveTo(280, 180);
ctx.lineTo(290, 190);
ctx.strokeStyle = "#a67c63";
ctx.lineWidth = 2;
ctx.stroke();

// 珍珠耳環
ctx.beginPath();
ctx.arc(230, 200, 8, 0, Math.PI * 2);
ctx.fillStyle = "#ddd";
ctx.fill();

// 2026 Workbook
