// put some code here

const span = document.getElementById("ex3-span");

let lastTime = performance.now();
let value = 0;
let colorValue = 0;
const colors = ["#00ff00", "#ffff00", "#ff0000"]; // green, yellow, red

function hexToRgb(hex: string) {
    return {
        r: parseInt(hex.slice(1, 3), 16),
        g: parseInt(hex.slice(3, 5), 16),
        b: parseInt(hex.slice(5, 7), 16),
    };
}

function animate(time: number) {
    const delta = (time - lastTime) / 1000;
    lastTime = time;

    value += delta;

    if (value >= 1) {
        value = 0;
        colorValue = (colorValue + 1) % colors.length;
    }

    const c0 = hexToRgb(colors[colorValue]);
    const c1 = hexToRgb(colors[(colorValue + 1) % colors.length]);

    const r = value * c1.r + (1 - value) * c0.r;
    const g = value * c1.g + (1 - value) * c0.g;
    const b = value * c1.b + (1 - value) * c0.b;

    span!.style.backgroundColor = `rgb(${r}, ${g}, ${b})`;

    requestAnimationFrame(animate);
}

requestAnimationFrame(animate);
// 2026 Workbook
