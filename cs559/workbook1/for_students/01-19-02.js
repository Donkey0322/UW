// JavaScript file to be filled in by the student for Box 4-2
// we'll give you something to get started...

// you should start by getting the canvas, then draw whatever you want!
// Be sure to use the Canvas drawing API, not SVG!

const canvas = document.getElementById("canvas1");
const ctx = canvas.getContext("2d");

ctx.fillStyle = "black";
ctx.fillRect(0, 0, 500, 800);

// neck
ctx.beginPath();
ctx.moveTo(180, 325);
ctx.lineTo(190, 350);
ctx.lineTo(230, 340);
ctx.lineTo(230, 300);
ctx.closePath();
ctx.fillStyle = "#CE916F";
ctx.fill();

// face
ctx.beginPath();
ctx.moveTo(100, 200);
ctx.quadraticCurveTo(90, 325, 175, 325);
ctx.quadraticCurveTo(250, 325, 250, 250);
ctx.quadraticCurveTo(125, 150, 100, 200);

ctx.closePath();
ctx.fillStyle = "#F6D2B8";
ctx.fill();

// ear
ctx.beginPath();
ctx.arc(245, 250, 25, -Math.PI / 2, Math.PI / 2);
ctx.fillStyle = "#D59875";
ctx.fill();

// head wrap
ctx.beginPath();
ctx.moveTo(135, 140);
ctx.quadraticCurveTo(280, -10, 295, 180);
ctx.closePath();
ctx.fillStyle = "#F7DDA0";
ctx.fill();

ctx.beginPath();
ctx.moveTo(100, 200);
ctx.quadraticCurveTo(125, 150, 250, 250);
ctx.quadraticCurveTo(300, 225, 295, 180);
ctx.quadraticCurveTo(175, 50, 100, 180);
ctx.closePath();
ctx.fillStyle = "#7198C8";
ctx.fill();

// clothes
ctx.beginPath();
ctx.moveTo(60, 650);
ctx.lineTo(150, 420);
ctx.lineTo(165, 370);
ctx.lineTo(290, 340);
ctx.lineTo(400, 650);
ctx.fillStyle = "#B18B52";
ctx.fill();

// collar
ctx.beginPath();
ctx.moveTo(155, 360);
ctx.quadraticCurveTo(180, 350, 290, 320);
ctx.lineTo(295, 345);
ctx.quadraticCurveTo(180, 360, 155, 390);
ctx.closePath();
ctx.fillStyle = "#ffffff";
ctx.fill();

// headband
ctx.beginPath();
ctx.moveTo(290, 150);
ctx.quadraticCurveTo(320, 180, 350, 400);
ctx.lineTo(270, 420);
ctx.closePath();
ctx.fillStyle = "#F6DDA0CC";
ctx.fill();

ctx.beginPath();
ctx.moveTo(350, 400);
ctx.lineTo(360, 450);
ctx.lineTo(265, 460);
ctx.lineTo(270, 420);
ctx.closePath();
ctx.fillStyle = "#7198C8CC"; // 80% opacity
ctx.fill();

// eye
ctx.beginPath();
ctx.arc(130, 230, 17, 0, 2 * Math.PI);
ctx.closePath();
ctx.fillStyle = "white";
ctx.fill();

ctx.beginPath();
ctx.arc(130, 230, 10, 0, 2 * Math.PI);
ctx.closePath();
ctx.fillStyle = "black";
ctx.fill();

ctx.beginPath();
ctx.arc(180, 233, 17, 0, 2 * Math.PI);
ctx.closePath();
ctx.fillStyle = "white";
ctx.fill();

ctx.beginPath();
ctx.arc(180, 233, 10, 0, 2 * Math.PI);
ctx.closePath();
ctx.fillStyle = "black";
ctx.fill();

// nose
ctx.beginPath();
ctx.moveTo(150, 235);
ctx.lineTo(140, 260);
ctx.lineTo(150, 260);
// ctx.lineTo(200, 233);
ctx.strokeStyle = "black";
ctx.lineWidth = 2;
ctx.stroke();

// smile
ctx.beginPath();
ctx.arc(150, 280, 10, 0, Math.PI);
ctx.strokeStyle = "red";
ctx.lineWidth = 2;
ctx.stroke();

// earrings
ctx.beginPath();
ctx.moveTo(250, 270);
ctx.lineTo(250, 285);
ctx.strokeStyle = "white";
ctx.lineWidth = 2;
ctx.stroke();

ctx.beginPath();
ctx.arc(250, 290, 10, -Math.PI, Math.PI);
ctx.fillStyle = "white";
ctx.fill();

// 2026 Workbook
