// 03-20-01.ts
// Spiral: x = (200 + 180 u cos(2π 4u), 200 + 180 u sin(2π 4u)), u in [0, 1]
const TAU = Math.PI * 2;
function spiral(u) {
    const r = 180 * u;
    const ang = TAU * 4 * u;
    const x = 200 + r * Math.cos(ang);
    const y = 200 + r * Math.sin(ang);
    return [x, y];
}
function spiralDerivative(u) {
    const k = TAU * 4;
    const ang = k * u;
    const dx = 180 * Math.cos(ang) - 180 * u * k * Math.sin(ang);
    const dy = 180 * Math.sin(ang) + 180 * u * k * Math.cos(ang);
    return [dx, dy];
}
function getCheckbox() {
    const el = document.getElementById("connect");
    if (!el)
        throw new Error("Missing checkbox");
    return el;
}
function getSlider() {
    const el = document.getElementById("points");
    if (!el)
        throw new Error("Missing slider");
    return el;
}
function getPointsLabel() {
    const el = document.getElementById("pointsLabel");
    if (!el)
        throw new Error("Missing pointsLabel");
    return el;
}
function getBezierCheckbox() {
    const el = document.getElementById("useBezier");
    if (!el)
        throw new Error("Missing useBezier checkbox");
    return el;
}
function draw() {
    const canvas = document.getElementById("canvas1");
    if (!(canvas instanceof HTMLCanvasElement))
        throw new Error("Canvas is not HTML Element");
    const ctx = canvas.getContext("2d");
    if (ctx === null)
        throw new Error("Context is not HTML Element");
    const connectBox = getCheckbox();
    const connect = connectBox.checked;
    const bezier = getBezierCheckbox();
    bezier.disabled = !connect;
    const useBezier = bezier.checked;
    const n = Math.max(2, parseInt(getSlider().value, 10) || 100);
    getPointsLabel().textContent = String(n);
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    const us = [];
    for (let i = 0; i < n; i++)
        us.push(i / (n - 1));
    if (!connect) {
        for (const u of us) {
            const [x, y] = spiral(u);
            ctx.beginPath();
            ctx.arc(x, y, 2, 0, TAU);
            ctx.fill();
        }
        return;
    }
    if (!useBezier) {
        const [x0, y0] = spiral(us[0]);
        ctx.beginPath();
        ctx.moveTo(x0, y0);
        for (let i = 1; i < us.length; i++) {
            const [x, y] = spiral(us[i]);
            ctx.lineTo(x, y);
        }
        ctx.stroke();
        return;
    }
    ctx.beginPath();
    const [sx, sy] = spiral(us[0]);
    ctx.moveTo(sx, sy);
    for (let i = 0; i < us.length - 1; i++) {
        const u0 = us[i];
        const u1 = us[i + 1];
        const du = u1 - u0;
        const [x0, y0] = spiral(u0);
        const [x3, y3] = spiral(u1);
        const [dx0, dy0] = spiralDerivative(u0);
        const [dx1, dy1] = spiralDerivative(u1);
        const x1 = x0 + (du / 3) * dx0;
        const y1 = y0 + (du / 3) * dy0;
        const x2 = x3 - (du / 3) * dx1;
        const y2 = y3 - (du / 3) * dy1;
        ctx.bezierCurveTo(x1, y1, x2, y2, x3, y3);
    }
    ctx.stroke();
}
function main() {
    const checkbox = getCheckbox();
    const slider = getSlider();
    const bezier = getBezierCheckbox();
    const redraw = () => draw();
    checkbox.addEventListener("change", redraw);
    slider.addEventListener("input", redraw);
    bezier.addEventListener("change", redraw);
    draw();
}
main();
