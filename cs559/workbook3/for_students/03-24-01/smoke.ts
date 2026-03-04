import type { Context } from "./type.js";

interface Smoke {
  x: number;
  y: number;
  age: number;
}

const smoke: Smoke[] = [];

export function spawnSmoke(x: number, y: number) {
  smoke.push({
    x,
    y,
    age: 0,
  });
}

export function updateSmoke() {
  for (const s of smoke) {
    s.y -= 0.5;
    s.x += (Math.random() - 0.5) * 0.3;
    s.age++;
  }

  while (smoke.length > 40) {
    smoke.shift();
  }
}

export function drawSmoke(ctx: Context) {
  for (const s of smoke) {
    const r = 3 + s.age * 0.3;

    ctx.beginPath();
    ctx.fillStyle = `rgba(200,200,200,${1 - s.age / 60})`;
    ctx.arc(s.x, s.y, r, 0, Math.PI * 2);
    ctx.fill();
  }
}
