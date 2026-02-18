// @ts-check
export {};

const canvas = document.getElementById("canvas") as HTMLCanvasElement;

type Context = CanvasRenderingContext2D;
const ctx = canvas.getContext("2d") as Context;

interface Point {
    x: number;
    y: number;
}

function clamp(x: number, a: number, b: number): number {
    return Math.max(a, Math.min(b, x));
}
function add(a: Point, b: Point): Point {
    return { x: a.x + b.x, y: a.y + b.y };
}
function sub(a: Point, b: Point): Point {
    return { x: a.x - b.x, y: a.y - b.y };
}
function multiply(a: Point, s: number): Point {
    return { x: a.x * s, y: a.y * s };
}
function normalize(v: Point): Point {
    const l = Math.hypot(v.x, v.y);
    return l > 1e-6 ? { x: v.x / l, y: v.y / l } : { x: 1, y: 0 };
}
function perp(v: Point): Point {
    return { x: -v.y, y: v.x };
}

function roundedRectPath(ctx: Context, x: number, y: number, w: number, h: number, r: number) {
    r = clamp(r, 0, Math.min(w, h) / 2);
    ctx.beginPath();
    ctx.moveTo(x + r, y);
    ctx.arcTo(x + w, y, x + w, y + h, r);
    ctx.arcTo(x + w, y + h, x, y + h, r);
    ctx.arcTo(x, y + h, x, y, r);
    ctx.arcTo(x, y, x + w, y, r);
    ctx.closePath();
}

function fillCircle(ctx: Context, x: number, y: number, r: number) {
    ctx.beginPath();
    ctx.arc(x, y, r, 0, Math.PI * 2);
    ctx.fill();
}

const BG = "#f6f2e8";

// desert palette
const SAND_A = "#c9b07a";
const SAND_B = "#b79a63";
const STRIPE = "rgba(80,55,20,0.18)";

// body coil look
const COIL_POINTS = 110;
const COIL_TURNS = 2.2; // number of turns
const COIL_RADIUS = 120; // radius of the coil
const COIL_THICK = 34; // thickness of the coil
const COIL_TAPER = 0.55; // taper of the coil

// tail chain
const TAIL_JOINTS = 12;
const TAIL_LEN = 22;
const TAIL_THICK = 16;

// motion speed
const BODY_BREATH = 0.1; // breathing of the coil
const RATTLE_FREQ = 14.0; // frequency of the tail
const TAIL_WIGGLE = 0.55; // wiggle range of the tail

function drawHead(ctx: Context, time: number) {
    ctx.save();

    // head base
    ctx.fillStyle = SAND_A;
    roundedRectPath(ctx, -34, -20, 68, 40, 14);
    ctx.fill();

    // cheeks
    ctx.fillStyle = SAND_B;
    roundedRectPath(ctx, 8, -12, 30, 24, 10);
    ctx.fill();

    // eyes
    ctx.fillStyle = "#fff";
    fillCircle(ctx, -12, -6, 5);
    fillCircle(ctx, 10, -6, 5);
    ctx.fillStyle = "#111";
    fillCircle(ctx, -12, -6, 2.2);
    fillCircle(ctx, 10, -6, 2.2);

    // nostrils
    ctx.fillStyle = "rgba(0,0,0,0.25)";
    fillCircle(ctx, 24, -3, 2.1);
    fillCircle(ctx, 24, 3, 2.1);

    // tongue
    const flick = 0.5 + 0.5 * Math.sin(time * 6.0);
    ctx.strokeStyle = "#b34";
    ctx.lineWidth = 2;
    ctx.lineCap = "round";
    ctx.beginPath();
    ctx.moveTo(30, 0);
    ctx.lineTo(44 + 8 * flick, 0);
    ctx.moveTo(42 + 8 * flick, 0);
    ctx.lineTo(52 + 12 * flick, -6);
    ctx.moveTo(42 + 8 * flick, 0);
    ctx.lineTo(52 + 12 * flick, 6);
    ctx.stroke();

    ctx.restore();
}

function buildCoilCenterline(time: number, origin: Point): Point[] {
    // define the points of the coil centerline
    const points: Point[] = [];
    const breath = 1 + BODY_BREATH * Math.sin(time * 1.1);
    for (let i = 0; i < COIL_POINTS; i++) {
        const u = i / (COIL_POINTS - 1);

        const angle = u * (Math.PI * 2 * COIL_TURNS);
        const radius = COIL_RADIUS * (1 - 0.55 * u) * breath;
        const wobble = 6 * Math.sin(time * 1.2 - u * 8);

        const x = Math.cos(angle) * (radius + wobble);
        const y = Math.sin(angle) * (radius * 0.7 + wobble);
        points.push(add(origin, { x, y }));
    }
    return points;
}

function drawTube(ctx: Context, center: Point[]) {
    if (center.length < 3) return;

    const left: Point[] = [];
    const right: Point[] = [];

    // define left and right points of the tube
    for (let i = 0; i < center.length; i++) {
        const p = center[i];
        const pPrev = center[Math.max(0, i - 1)];
        const pNext = center[Math.min(center.length - 1, i + 1)];
        const tangent = normalize(sub(pNext, pPrev));
        const n = perp(tangent);

        const u = i / (center.length - 1);
        const thick = COIL_THICK * (1 - COIL_TAPER * u);

        left.push(add(p, multiply(n, thick * 0.5)));
        right.push(add(p, multiply(n, -thick * 0.5)));
    }
    ctx.save();

    // body
    ctx.fillStyle = SAND_A;
    ctx.beginPath();
    ctx.moveTo(left[0].x, left[0].y);
    for (let i = 1; i < left.length; i++) ctx.lineTo(left[i].x, left[i].y);
    for (let i = right.length - 1; i >= 0; i--) ctx.lineTo(right[i].x, right[i].y);
    ctx.closePath();
    ctx.fill();

    // belly
    ctx.globalAlpha = 0.45;
    ctx.fillStyle = SAND_B;
    ctx.beginPath();
    ctx.moveTo(right[0].x, right[0].y);
    for (let i = 1; i < right.length; i++) ctx.lineTo(right[i].x, right[i].y);
    for (let i = center.length - 1; i >= 0; i--) ctx.lineTo(center[i].x, center[i].y);
    ctx.closePath();
    ctx.fill();
    ctx.globalAlpha = 1;

    // stripes
    ctx.strokeStyle = STRIPE;
    ctx.lineWidth = 6;
    ctx.lineCap = "round";
    for (let i = 6; i < center.length - 6; i += 6) {
        const p = center[i];
        const pNext = center[i + 1];
        const tangent = normalize(sub(pNext, p));
        const n = perp(tangent);
        const u = i / (center.length - 1);
        const thick = COIL_THICK * (1 - COIL_TAPER * u);

        const a = add(p, multiply(n, thick * 0.28));
        const b = add(p, multiply(n, -thick * 0.28));
        ctx.beginPath();
        ctx.moveTo(a.x, a.y);
        ctx.lineTo(b.x, b.y);
        ctx.stroke();
    }

    ctx.restore();
}

function drawTail(ctx: Context, time: number, basePos: Point, baseDir: Point) {
    ctx.save();

    ctx.translate(basePos.x, basePos.y);
    const baseAngle = Math.atan2(baseDir.y, baseDir.x);
    ctx.rotate(baseAngle);
    ctx.translate(10, 0);

    let segmentLength = TAIL_LEN;
    let thickness = TAIL_THICK;

    for (let i = 0; i < TAIL_JOINTS; i++) {
        const amp = Math.pow(0.92, i);
        const angle = Math.sin(time * RATTLE_FREQ - i * 0.95) * (TAIL_WIGGLE * amp);

        ctx.rotate(angle);
        ctx.fillStyle = i % 2 === 0 ? "#dec996" : "#c8ae76";
        roundedRectPath(ctx, 0, -thickness / 2, segmentLength, thickness, thickness / 2);
        ctx.fill();

        // joint ring
        ctx.save();
        ctx.translate(0, 0);
        ctx.fillStyle = "rgba(80,55,20,0.22)";
        roundedRectPath(ctx, -3, -thickness * 0.55, 7, thickness * 1.1, 4);
        ctx.fill();

        ctx.restore();
        ctx.translate(segmentLength, 0);

        segmentLength *= 0.975;
        thickness = Math.max(6, thickness * 0.93);
    }

    const shake = 0.7 * Math.sin(time * (RATTLE_FREQ * 1.1));
    ctx.rotate(shake);

    for (let i = 0; i < 5; i++) {
        ctx.fillStyle = i % 2 === 0 ? "#e2c17e" : "#caa46a";
        roundedRectPath(ctx, i * 12, -8, 14, 16, 5);
        ctx.fill();
    }

    ctx.restore();
}

function drawScene(time: number) {
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, canvas.width, canvas.height);

    const origin: Point = { x: canvas.width * 0.5, y: canvas.height * 0.6 };
    const coil = buildCoilCenterline(time, origin);

    drawTube(ctx, coil);

    // head
    const headPos = coil[0];
    const headNeck = coil[3];
    const headDirection = normalize(sub(headPos, headNeck));
    ctx.save();
    ctx.translate(headPos.x, headPos.y);
    const baseAngle = Math.atan2(headDirection.y, headDirection.x);
    const headSway = Math.sin(time * 1.6) * 0.18 + Math.sin(time * 0.7) * 0.05;
    ctx.rotate(baseAngle + headSway);
    drawHead(ctx, time);
    ctx.restore();

    // tail
    const n = coil.length;
    const baseIndex = n - 1;
    const basePos = coil[baseIndex];
    const tailDirection = normalize(sub(coil[baseIndex], coil[baseIndex - 3]));
    drawTail(ctx, time, basePos, tailDirection);
}

/**
 * @param {DOMHighResTimeStamp} timestamp
 */
function loop(timestamp: DOMHighResTimeStamp) {
    const time = timestamp / 1000;
    drawScene(time);
    window.requestAnimationFrame(loop);
}

window.requestAnimationFrame(loop);
