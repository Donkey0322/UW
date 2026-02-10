/**
 * Starter file for 01-23-01.js - the only exercise of page 8 of Workbook 2
 */

export {};

let isValentineDay = false;
const valentineDaySwitch = document.getElementById("valentine-day-switch") as HTMLButtonElement;

// Find the canvas and start!
const canvas = document.getElementById("box2canvas") as HTMLCanvasElement;
const context = canvas.getContext("2d")!;

canvas.style.backgroundColor = "black";

interface Path {
    destinationX: number;
    destinationY: number;
    originX: number;
    originY: number;
    x: number;
    y: number;
    time: number;
}

interface Firework {
    x: number;
    y: number;
    s: number;
    vx: number;
    vy: number;
    r: number;
    g: number;
    b: number;
    a: number;
    born: number;
    life: number;
    time: number;
}

let paths: Path[] = [];
let fireworks: Firework[] = [];

canvas.onclick = function (event: MouseEvent) {
    const x = event.clientX;
    const y = event.clientY;

    const box = (event.target as HTMLCanvasElement).getBoundingClientRect();
    const mx = x - box.left;
    const my = y - box.top;

    const originX = Math.random() * canvas.width;
    const originY = canvas.height;

    paths.push({
        destinationX: mx,
        destinationY: my,
        originX,
        originY,
        x: originX,
        y: originY,
        time: performance.now(),
    });
};

function createFirework(x: number, y: number): void {
    const r = Math.random() * 255;
    const g = Math.random() * 255;
    const b = Math.random() * 255;

    for (let i = 0; i < 50; i++) {
        const vx = (Math.random() - 0.5) * 500;
        const vy = (Math.random() - 0.5) * 500;
        fireworks.push({
            x,
            y,
            s: 3,
            vx,
            vy,
            r,
            g,
            b,
            a: 1,
            born: performance.now(),
            life: 1000,
            time: performance.now(),
        });
    }
}

interface Dot {
    lx: number;
    ly: number;
    vx: number;
    vy: number;
    r: number;
    a: number;
    dieAt: number;
    fade: number;
}

interface HeartCloud {
    x: number;
    y: number;
    d0: number;
    grow: number;
    born: number;
    dots: Dot[];
}
let hearts: HeartCloud[] = [];

function spawnHeart(x: number, y: number): void {
    const d0 = 120;
    const grow = 0.35;
    const born = performance.now();

    const p = new Path2D();

    const d = d0;
    const k = -d / 2;

    p.moveTo(k, k + d / 4);
    p.quadraticCurveTo(k, k, k + d / 4, k);
    p.quadraticCurveTo(k + d / 2, k, k + d / 2, k + d / 4);
    p.quadraticCurveTo(k + d / 2, k, k + (d * 3) / 4, k);
    p.quadraticCurveTo(k + d, k, k + d, k + d / 4);
    p.quadraticCurveTo(k + d, k + d / 2, k + (d * 3) / 4, k + (d * 3) / 4);
    p.lineTo(k + d / 2, k + d);
    p.lineTo(k + d / 4, k + (d * 3) / 4);
    p.quadraticCurveTo(k, k + d / 2, k, k + d / 4);
    p.closePath();

    const dots: Dot[] = [];
    const count = 450;

    while (dots.length < count) {
        const rx = k + Math.random() * d;
        const ry = k + Math.random() * d;

        if (context.isPointInPath(p, rx, ry)) {
            const dist = Math.hypot(rx, ry) || 1;
            const nx = rx / dist;
            const ny = ry / dist;

            const speed = 40 + Math.random() * 60;

            dots.push({
                lx: rx,
                ly: ry,
                vx: nx * speed,
                vy: ny * speed,
                r: 1.2 + Math.random() * 1.2,
                a: 1,
                dieAt: born + 150 + Math.random() * 500,
                fade: 250 + Math.random() * 300,
            });
        }
    }

    hearts.push({
        x,
        y,
        d0,
        grow,
        born,
        dots,
    });
}

valentineDaySwitch.onclick = () => {
    isValentineDay = !isValentineDay;
    if (isValentineDay) {
        valentineDaySwitch.style.backgroundColor = "pink";
        fireworks = [];
    } else {
        valentineDaySwitch.style.backgroundColor = "white";
        hearts = [];
    }
};

function animate(time: number): void {
    context.clearRect(0, 0, canvas.width, canvas.height);

    paths.forEach((path) => {
        path.x += ((path.destinationX - path.originX) * (time - path.time)) / 500;
        path.y += ((path.destinationY - path.originY) * (time - path.time)) / 500;
        path.time = time;
    });
    paths = paths.filter((path) => {
        const xReached =
            Math.abs(path.x - path.destinationX) + Math.abs(path.x - path.originX) >=
            Math.abs(path.destinationX - path.originX);
        const yReached = path.y <= path.destinationY;

        if (!xReached || !yReached) {
            return true;
        } else {
            if (isValentineDay) {
                spawnHeart(path.destinationX, path.destinationY);
            } else {
                createFirework(path.destinationX, path.destinationY);
            }
            return false;
        }
    });
    paths.forEach((path) => {
        context.beginPath();
        context.fillStyle = "gold";
        context.arc(path.x, path.y, 3, 0, 2 * Math.PI);
        context.fill();
    });

    if (Math.random() < 0.03) {
        if (isValentineDay) {
            spawnHeart(Math.random() * canvas.width, Math.random() * 200);
        } else {
            createFirework(Math.random() * canvas.width, Math.random() * 200);
        }
    }

    const gravity = 600;

    fireworks.forEach((firework) => {
        const dt = (time - firework.time) / 1000;
        firework.time = time;
        firework.vy += gravity * dt;
        firework.x += firework.vx * dt;
        firework.y += firework.vy * dt;

        const age = time - firework.born;
        firework.a = 1 - age / firework.life;
    });

    fireworks = fireworks.filter((firework) => {
        return (
            firework.a > 0 &&
            firework.x > 0 &&
            firework.y > 0 &&
            firework.x < canvas.width &&
            firework.y < canvas.height
        );
    });
    fireworks.forEach((firework) => {
        context.fillStyle = `rgba(${firework.r}, ${firework.g}, ${firework.b}, ${firework.a})`;
        context.fillRect(
            firework.x - firework.s,
            firework.y - firework.s,
            firework.s * 2,
            firework.s * 2
        );
    });

    hearts.forEach((heart) => {
        const age = (time - heart.born) / 1000;

        heart.dots.forEach((dot) => {
            const ox = dot.vx * age;
            const oy = dot.vy * age;

            if (time >= dot.dieAt) {
                const t = (time - dot.dieAt) / dot.fade;
                dot.a = Math.max(0, 1 - t);
            }

            if (dot.a > 0) {
                const px = heart.x + dot.lx + ox;
                const py = heart.y + dot.ly + oy;

                context.fillStyle = `rgba(255,80,120,${dot.a})`;
                context.beginPath();
                context.arc(px, py, dot.r, 0, Math.PI * 2);
                context.fill();
            }
        });
    });

    hearts = hearts.filter((h) => h.dots.some((d) => d.a > 0));
    window.requestAnimationFrame(animate);
}
animate(performance.now());

// 2026 Workbook
