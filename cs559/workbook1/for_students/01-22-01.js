/**
 * Starter file for 01-22-01.js - the only exercise of page 7 of Workbook 2
 */

// @ts-check
export {};

let circles = [];
let clickOnHover = false;

// Find the canvas and start!
let canvas = /** @type {HTMLCanvasElement} */ (document.getElementById("box1canvas"));
let context = canvas.getContext("2d");

canvas.onclick = function (event) {
    const x = event.clientX;
    const y = event.clientY;

    let box = /** @type {HTMLCanvasElement} */ (event.target).getBoundingClientRect();
    const mx = x - box.left;
    const my = y - box.top;

    if (clickOnHover) {
        circles.forEach(function (circle) {
            if (Math.sqrt((circle.x - mx) ** 2 + (circle.y - my) ** 2) < circle.r) {
                circle.colors = ["red", "orange"];
            }
        });
    } else {
        circles.push({ x: mx, y: my, r: 10, colors: ["green", "yellow"], colorValue: 1 });
    }
};

canvas.onmousemove = function (event) {
    const x = event.clientX;
    const y = event.clientY;

    let box = /** @type {HTMLCanvasElement} */ (event.target).getBoundingClientRect();
    const mx = x - box.left;
    const my = y - box.top;

    let isOver = false;
    circles.forEach(function (circle) {
        if (Math.sqrt((circle.x - mx) ** 2 + (circle.y - my) ** 2) < circle.r) {
            circle.colorValue = 1;
            isOver = true;
        } else {
            circle.colorValue = 0;
        }
    });
    if (isOver) {
        canvas.style.cursor = "pointer";
        clickOnHover = true;
    } else {
        canvas.style.cursor = "default";
        clickOnHover = false;
    }
};

function animate() {
    context.clearRect(0, 0, canvas.width, canvas.height);

    circles.forEach(function (circle) {
        context.fillStyle = circle.colors[circle.colorValue];
        context.beginPath();
        context.arc(circle.x, circle.y, circle.r, 0, 2 * Math.PI);
        context.fill();
    });

    window.requestAnimationFrame(animate);
}
animate();
