const canvas = document.getElementById("creative1canvas");
const ctx = canvas.getContext("2d");

let lastTime = performance.now();
const surfaceY = canvas.height * 0.33;
let speed = 0;
const speedSlider = document.getElementById("speed-slider");
speedSlider.addEventListener("input", (e) => {
    speed = parseInt(e.target.value);
});

function rand(a, b) {
    return a + Math.random() * (b - a);
}

const bubbles = [];

function spawnBubble(x, y, big = false) {
    const r = big ? rand(8, 18) : rand(2, 8);
    bubbles.push({
        x,
        y,
        r,
        vy: rand(25, 80) * (big ? 0.7 : 1),
        vx: rand(-12, 12),
        wobble: rand(0.8, 2.2),
        phase: rand(0, Math.PI * 2),
        life: 0,
        maxLife: rand(5, 10),
    });
}

function spawnFromBottom(n = 3) {
    for (let i = 0; i < n; i++) {
        spawnBubble(rand(0, canvas.width), canvas.height + rand(10, 80));
    }
}

canvas.addEventListener("mousedown", (e) => {
    const rect = canvas.getBoundingClientRect();
    const x = (e.clientX - rect.left) * (canvas.width / rect.width);
    const y = (e.clientY - rect.top) * (canvas.height / rect.height);
    for (let i = 0; i < 18; i++) spawnBubble(x + rand(-20, 20), y + rand(-10, 30), i % 6 === 0);
});

function drawBackground(time) {
    const w = canvas.width;
    const h = canvas.height;

    const sky = ctx.createLinearGradient(0, 0, 0, surfaceY);
    sky.addColorStop(0, "#bfe9ff");
    sky.addColorStop(1, "#6ec6ff");
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, w, surfaceY);

    const water = ctx.createLinearGradient(0, surfaceY, 0, h);
    water.addColorStop(0, "#1aa6c9");
    water.addColorStop(0.55, "#0a5a7a");
    water.addColorStop(1, "#042b3a");
    ctx.fillStyle = water;
    ctx.fillRect(0, surfaceY, w, h - surfaceY);

    ctx.beginPath();
    for (let x = 0; x <= w; x += 8) {
        const wave =
            Math.sin(x * 0.02 + time * 0.002) * 4 + Math.sin(x * 0.045 - time * 0.0014) * 2;
        const y = surfaceY + wave;
        if (x === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.lineWidth = 2;
    ctx.strokeStyle = "rgba(255,255,255,0.55)";
    ctx.stroke();
}

function drawBubble(b) {
    const nearSurface = Math.max(0, Math.min(1, (b.y - (surfaceY - 20)) / 60));
    const alpha = 0.75 * nearSurface * (1 - b.life / b.maxLife);
    if (alpha <= 0) return;

    ctx.save();
    ctx.globalAlpha = alpha;
    ctx.beginPath();
    ctx.arc(b.x, b.y, b.r, 0, Math.PI * 2);
    ctx.strokeStyle = "rgba(220,250,255,0.85)";
    ctx.lineWidth = Math.max(1, b.r * 0.12);
    ctx.stroke();
    ctx.restore();
}

function animate(time) {
    const delta = Math.min(0.033, (time - lastTime) / 1000);
    lastTime = time;
    const base = 2 + Math.floor(canvas.width / 500) * (1 + speed / 3);
    if (Math.random() < 0.75) spawnFromBottom(base);

    drawBackground(time);

    bubbles.forEach((bubble, index) => {
        bubble.life += delta;
        bubble.y -= bubble.vy * delta * (1 + speed / 3);
        bubble.phase += bubble.wobble * delta;
        bubble.x += (bubble.vx + Math.sin(bubble.phase) * 10) * delta;
        if (bubble.x < -50) bubble.x = canvas.width + 50;
        if (bubble.x > canvas.width + 50) bubble.x = -50;
        drawBubble(bubble);
        if (bubble.life > bubble.maxLife || bubble.y < surfaceY - 30) {
            bubbles.splice(index, 1);
        }
    });

    requestAnimationFrame(animate);
}

requestAnimationFrame(animate);

// 2026 Workbook
