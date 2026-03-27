export {};

type Vec2 = { x: number; y: number };

type Rotor = {
    position: Vec2;
    speed: number;
    angle: number;
    bladeLength: number;
    bladeWidth: number;
    radius: number;
    alive: boolean;
};

type Copter = {
    orbitCenter: Vec2;
    orbitRadius: number;
    orbitOmega: number;
    bodyHalf: number;
    armLen: number;
    rotors: Rotor[];
    theta: number;
    falling: boolean;
    fallVy: number;
    worldX: number;
    worldY: number;
    pathType: "circle" | "lemniscate";
    style?: "basic" | "futuristic";
};

type Pose = { x: number; y: number; heading: number };

const canvas = document.getElementById("canvas1") as HTMLCanvasElement;
const ctx = canvas.getContext("2d")!;

const W = canvas.width;
const H = canvas.height;

//
// =======================
//   COPTER
// =======================
//
const copters: Copter[] = [
    {
        orbitCenter: { x: W / 2, y: H / 2 },
        orbitRadius: Math.min(W, H) * 0.2,
        orbitOmega: 0.00055,
        bodyHalf: 14,
        armLen: 55,
        theta: 0,
        falling: false,
        fallVy: 0,
        worldX: W / 2,
        worldY: H / 2,
        pathType: "circle",
        rotors: [
            {
                position: { x: 55, y: 0 },
                speed: 0.01,
                angle: 0,
                bladeLength: 22,
                bladeWidth: 6,
                radius: 18,
                alive: true,
            },
            {
                position: { x: -55, y: 0 },
                speed: -0.014,
                angle: 0,
                bladeLength: 24,
                bladeWidth: 6,
                radius: 18,
                alive: true,
            },
            {
                position: { x: 0, y: 55 },
                speed: 0.018,
                angle: 0,
                bladeLength: 20,
                bladeWidth: 5,
                radius: 18,
                alive: true,
            },
            {
                position: { x: 0, y: -55 },
                speed: -0.022,
                angle: 0,
                bladeLength: 26,
                bladeWidth: 6,
                radius: 18,
                alive: true,
            },
        ],
    },
    {
        orbitCenter: { x: W / 2, y: H / 2 },
        orbitRadius: 150,
        orbitOmega: 0.0007,
        bodyHalf: 16,
        armLen: 60,
        theta: 1.5,
        falling: false,
        fallVy: 0,
        worldX: W / 2,
        worldY: H / 2,
        pathType: "lemniscate",
        style: "futuristic",

        rotors: [
            {
                position: { x: 60, y: 0 },
                speed: 0.012,
                angle: 0,
                bladeLength: 18,
                bladeWidth: 5,
                radius: 16,
                alive: true,
            },
            {
                position: { x: -60, y: 0 },
                speed: -0.016,
                angle: 0,
                bladeLength: 18,
                bladeWidth: 5,
                radius: 16,
                alive: true,
            },
            {
                position: { x: 0, y: 60 },
                speed: 0.014,
                angle: 0,
                bladeLength: 18,
                bladeWidth: 5,
                radius: 16,
                alive: true,
            },
            {
                position: { x: 0, y: -60 },
                speed: -0.02,
                angle: 0,
                bladeLength: 18,
                bladeWidth: 5,
                radius: 16,
                alive: true,
            },
        ],
    },
];

function updateCopters(dt: number) {
    for (const copter of copters) {
        const { orbitCenter, orbitRadius, orbitOmega, falling } = copter;
        if (!falling) {
            copter.theta += orbitOmega * dt;

            if (copter.pathType === "circle") {
                copter.worldX = orbitCenter.x + orbitRadius * Math.cos(copter.theta);
                copter.worldY = orbitCenter.y + orbitRadius * Math.sin(copter.theta);
            } else {
                const a = orbitRadius;
                const t = copter.theta;

                copter.worldX = orbitCenter.x + a * Math.sin(t);
                copter.worldY = orbitCenter.y + a * Math.sin(t) * Math.cos(t);
            }

            if (copter.rotors.every((r) => !r.alive)) {
                copter.falling = true;
                copter.fallVy = 0;
            }
        } else {
            copter.fallVy += 0.002 * dt;
            copter.worldY += copter.fallVy * dt;
        }

        for (const rotor of copter.rotors) {
            if (rotor.alive) rotor.angle += rotor.speed * dt;
        }
    }
}

function drawRotor(rotor: Rotor) {
    const { position, radius, angle, bladeLength, bladeWidth } = rotor;
    ctx.save();
    ctx.translate(position.x, position.y);

    ctx.strokeStyle = "#222";
    ctx.beginPath();
    ctx.arc(0, 0, radius, 0, Math.PI * 2);
    ctx.stroke();

    ctx.rotate(angle);

    ctx.fillStyle = "#333";
    ctx.beginPath();
    ctx.arc(0, 0, 5, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = "#666";
    ctx.fillRect(-bladeLength, -bladeWidth / 2, bladeLength * 2, bladeWidth);
    ctx.rotate(Math.PI / 2);
    ctx.fillRect(-bladeLength, -bladeWidth / 2, bladeLength * 2, bladeWidth);

    ctx.restore();
}

function drawCopterBasic(copter: Copter) {
    const { bodyHalf, armLen, rotors } = copter;
    ctx.save();

    ctx.fillStyle = "#2ecc71";
    ctx.fillRect(-bodyHalf, -bodyHalf, bodyHalf * 2, bodyHalf * 2);

    ctx.fillStyle = "#1f8f4a";
    ctx.beginPath();
    ctx.moveTo(bodyHalf + 14, 0);
    ctx.lineTo(bodyHalf, -8);
    ctx.lineTo(bodyHalf, 8);
    ctx.closePath();
    ctx.fill();

    ctx.strokeStyle = "#1b5e20";
    ctx.lineWidth = 6;
    ctx.lineCap = "round";
    ctx.beginPath();
    ctx.moveTo(-armLen, 0);
    ctx.lineTo(armLen, 0);
    ctx.moveTo(0, -armLen);
    ctx.lineTo(0, armLen);
    ctx.stroke();

    for (const rotor of rotors) if (rotor.alive) drawRotor(rotor);

    ctx.restore();
}

function drawCopterFuturistic(copter: Copter) {
    const { bodyHalf, armLen, rotors } = copter;
    ctx.save();

    // hex body
    ctx.fillStyle = "#0f172a";
    ctx.beginPath();
    ctx.moveTo(0, -bodyHalf);
    ctx.lineTo(bodyHalf * 0.9, -bodyHalf * 0.4);
    ctx.lineTo(bodyHalf * 0.9, bodyHalf * 0.4);
    ctx.lineTo(0, bodyHalf);
    ctx.lineTo(-bodyHalf * 0.9, bodyHalf * 0.4);
    ctx.lineTo(-bodyHalf * 0.9, -bodyHalf * 0.4);
    ctx.closePath();
    ctx.fill();

    // glow core
    const g = ctx.createRadialGradient(0, 0, 2, 0, 0, bodyHalf);
    g.addColorStop(0, "#22d3ee");
    g.addColorStop(1, "rgba(34,211,238,0)");
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.arc(0, 0, bodyHalf * 0.8, 0, Math.PI * 2);
    ctx.fill();

    // nose
    ctx.fillStyle = "#38bdf8";
    ctx.beginPath();
    ctx.moveTo(bodyHalf + 12, 0);
    ctx.lineTo(bodyHalf * 0.7, -6);
    ctx.lineTo(bodyHalf * 0.7, 6);
    ctx.closePath();
    ctx.fill();

    // arms
    ctx.strokeStyle = "#67e8f9";
    ctx.lineWidth = 4;
    ctx.beginPath();
    ctx.moveTo(-armLen, 0);
    ctx.lineTo(armLen, 0);
    ctx.moveTo(0, -armLen);
    ctx.lineTo(0, armLen);
    ctx.stroke();

    // rotors
    for (const rotor of rotors) {
        if (!rotor.alive) continue;

        const { position, radius, angle, bladeLength, bladeWidth } = rotor;

        ctx.save();
        ctx.translate(position.x, position.y);

        ctx.strokeStyle = "#22d3ee";
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(0, 0, radius, 0, Math.PI * 2);
        ctx.stroke();

        ctx.rotate(angle);

        ctx.fillStyle = "#94a3b8";
        ctx.fillRect(-bladeLength, -bladeWidth / 2, bladeLength * 2, bladeWidth);
        ctx.rotate(Math.PI / 2);
        ctx.fillRect(-bladeLength, -bladeWidth / 2, bladeLength * 2, bladeWidth);

        ctx.fillStyle = "#22d3ee";
        ctx.beginPath();
        ctx.arc(0, 0, 4, 0, Math.PI * 2);
        ctx.fill();

        ctx.restore();
    }

    ctx.restore();
}

//
// =======================
//   TURRET + BULLETS
// =======================
//
interface Bullet {
    x: number;
    y: number;
    vx: number;
    vy: number;
    alive: boolean;
}

const turret = {
    x: W / 2,
    y: H - 40,
    length: 60,
    angle: 0,
    swingSpeed: 0.002,
};

const bullets: Bullet[] = [];
let shootRequested = false;

window.addEventListener("keydown", (e) => {
    if (e.code === "Space") shootRequested = true;
});

function updateTurret(dt: number, time: number) {
    turret.angle = Math.sin(time * turret.swingSpeed) * (Math.PI / 2);

    const dir = turret.angle - Math.PI / 2;

    if (shootRequested) {
        shootRequested = false;

        const tipX = turret.x + Math.cos(dir) * turret.length;
        const tipY = turret.y + Math.sin(dir) * turret.length;

        const speed = 0.7;

        bullets.push({
            x: tipX,
            y: tipY,
            vx: Math.cos(dir) * speed,
            vy: Math.sin(dir) * speed,
            alive: true,
        });
    }

    for (const b of bullets) {
        if (!b.alive) continue;
        b.x += b.vx * dt;
        b.y += b.vy * dt;

        if (b.x < -50 || b.x > W + 50 || b.y < -50 || b.y > H + 50) b.alive = false;
    }
}

function checkBulletRotorCollision(copter: Copter, pose: Pose) {
    for (const b of bullets) {
        if (!b.alive) continue;

        for (const r of copter.rotors) {
            if (!r.alive) continue;

            const cos = Math.cos(pose.heading);
            const sin = Math.sin(pose.heading);

            const rx = pose.x + r.position.x * cos - r.position.y * sin;
            const ry = pose.y + r.position.x * sin + r.position.y * cos;

            const dx = b.x - rx;
            const dy = b.y - ry;

            if (dx * dx + dy * dy < r.radius * r.radius) {
                r.alive = false;
                b.alive = false;

                copter.orbitOmega *= 1.4;
            }
        }
    }
}

function drawTurret() {
    ctx.save();

    ctx.fillStyle = "#555";
    ctx.fillRect(turret.x - 25, turret.y - 10, 50, 20);

    ctx.beginPath();
    ctx.arc(turret.x, turret.y, 6, 0, Math.PI * 2);
    ctx.fillStyle = "#222";
    ctx.fill();

    ctx.translate(turret.x, turret.y);
    ctx.rotate(turret.angle - Math.PI / 2);

    ctx.fillStyle = "#888";
    ctx.fillRect(0, -5, turret.length, 10);

    ctx.restore();
}

function drawBullets() {
    ctx.fillStyle = "red";
    for (const b of bullets) {
        if (!b.alive) continue;
        ctx.beginPath();
        ctx.arc(b.x, b.y, 4, 0, Math.PI * 2);
        ctx.fill();
    }
}

//
// =======================
//   LOOP
// =======================
//
function copterPose(copter: Copter): Pose {
    const t = copter.theta;

    let tx: number, ty: number;

    if (copter.pathType === "circle") {
        tx = -Math.sin(t);
        ty = Math.cos(t);
    } else {
        tx = Math.cos(t);
        ty = Math.cos(2 * t) - Math.sin(2 * t) / 2;
    }

    const heading = Math.atan2(ty, tx);

    return { x: copter.worldX, y: copter.worldY, heading };
}

let lastT: number | null = null;
function loop(timestamp: number) {
    if (lastT === null) lastT = timestamp;
    const dt = timestamp - lastT;
    lastT = timestamp;

    updateCopters(dt);
    updateTurret(dt, timestamp);

    ctx.clearRect(0, 0, W, H);
    ctx.fillStyle = "#f7f7f7";
    ctx.fillRect(0, 0, W, H);

    for (const copter of copters) {
        const pose = copterPose(copter);

        checkBulletRotorCollision(copter, pose);

        ctx.save();
        ctx.translate(pose.x, pose.y);
        ctx.rotate(pose.heading);
        copter.style === "futuristic" ? drawCopterFuturistic(copter) : drawCopterBasic(copter);
        ctx.restore();
    }

    drawTurret();
    drawBullets();

    requestAnimationFrame(loop);
}

requestAnimationFrame(loop);
