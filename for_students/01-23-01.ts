/**
 * Starter file for 01-23-01.js - the only exercise of page 8 of Workbook 2
 */

export {};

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
            createFirework(path.destinationX, path.destinationY);
            return false;
        }
    });
    paths.forEach((path) => {
        context.beginPath();
        context.fillStyle = "gold";
        context.arc(path.x, path.y, 3, 0, 2 * Math.PI);
        context.fill();
    });

    if (Math.random() < 0.01) {
        createFirework(Math.random() * canvas.width, Math.random() * canvas.height);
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
    window.requestAnimationFrame(animate);
}
animate(performance.now());

// 2026 Workbook
