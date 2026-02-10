// JavaScript file to be filled in by the student for Box 4-1
// we'll give you something to get started...

// you should start by getting the canvas

// then draw the 4 shapes

const canvas = document.getElementById("canvas1");
const ctx = canvas.getContext("2d");

function draw() {
    ctx.clearRect(0, 0, canvas.width, canvas.height);

    // circle
    ctx.beginPath();
    ctx.fillStyle = "#F8E";
    ctx.strokeStyle = "#846";
    ctx.lineWidth = 5;
    ctx.arc(50, 50, 25, 0, 2 * Math.PI);
    ctx.fill();
    ctx.stroke();

    // capsule
    ctx.beginPath();
    ctx.moveTo(125, 25);
    ctx.lineTo(150, 25);
    ctx.arc(175, 50, 25, -Math.PI / 2, Math.PI / 2);
    ctx.lineTo(125, 75);
    ctx.arc(125, 50, 25, Math.PI / 2, -Math.PI / 2);
    ctx.lineTo(125, 25);
    ctx.closePath();
    ctx.fillStyle = "lightpink";
    ctx.strokeStyle = "darkred";
    ctx.lineWidth = 5;
    ctx.fill();
    ctx.stroke();

    // triangle
    ctx.beginPath();
    const sideLength = 50;
    const height = (sideLength * Math.sqrt(3)) / 2;
    ctx.moveTo(50, 150 - height);
    ctx.lineTo(75, 150);
    ctx.lineTo(25, 150);
    ctx.closePath();
    ctx.fillStyle = "sandybrown";
    ctx.strokeStyle = "darkgoldenrod";
    ctx.lineWidth = 5;
    ctx.fill();
    ctx.stroke();

    // sawtooth
    ctx.beginPath();
    ctx.moveTo(100, 125);
    ctx.lineTo(125, 100);
    ctx.lineTo(150, 125);
    ctx.lineTo(175, 100);
    ctx.lineTo(200, 125);
    ctx.lineTo(200, 150);
    ctx.lineTo(100, 150);
    ctx.closePath();
    ctx.fillStyle = "gray";
    ctx.strokeStyle = "black";
    ctx.lineWidth = 5;
    ctx.fill();
    ctx.stroke();
}

draw();

// 2026 Workbook
