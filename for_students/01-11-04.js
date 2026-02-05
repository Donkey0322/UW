const span = document.getElementById("ex3-span");

let lastTime = performance.now();
let direction = 1;
let value = 0;

const colors = ["#ffffff", "#ff0000"];

function hexToRgb(hex) {
    return {
        r: parseInt(hex.slice(1, 3), 16),
        g: parseInt(hex.slice(3, 5), 16),
        b: parseInt(hex.slice(5, 7), 16),
    };
}

const c0 = hexToRgb(colors[0]);
const c1 = hexToRgb(colors[1]);

function animate(time) {
    const delta = (time - lastTime) / 1000;
    lastTime = time;

    value += direction * delta;

    if (value >= 1) {
        value = 1;
        direction = -1;
    }
    if (value <= 0) {
        value = 0;
        direction = 1;
    }

    const r = value * c1.r + (1 - value) * c0.r;
    const g = value * c1.g + (1 - value) * c0.g;
    const b = value * c1.b + (1 - value) * c0.b;

    span.style.backgroundColor = `rgb(${r}, ${g}, ${b})`;

    requestAnimationFrame(animate);
}

requestAnimationFrame(animate);
