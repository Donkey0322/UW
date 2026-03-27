export {};

// Workbook 3 - Student's Choice!
const canvas = document.getElementById("myCanvas") as HTMLCanvasElement;
type Context = CanvasRenderingContext2D;
const ctx = canvas.getContext("2d") as Context;

const TAU = Math.PI * 2;

type HelixPoint = {
  x: number;
  y: number;
  z: number; // depth cue in [-1, 1]
  ang: number; // angle along helix
};

function hsvToRgba(h: number, s: number, v: number, a: number = 1): string {
  // h in [0,1)
  const hh = ((h % 1) + 1) % 1;
  const index = Math.floor(hh * 6);
  const f = hh * 6 - index;

  const p = v * (1 - s);
  const q = v * (1 - f * s);
  const t = v * (1 - (1 - f) * s);

  let r = 0,
    g = 0,
    b = 0;
  switch (index % 6) {
    case 0:
      r = v;
      g = t;
      b = p;
      break;
    case 1:
      r = q;
      g = v;
      b = p;
      break;
    case 2:
      r = p;
      g = v;
      b = t;
      break;
    case 3:
      r = p;
      g = q;
      b = v;
      break;
    case 4:
      r = t;
      g = p;
      b = v;
      break;
    case 5:
      r = v;
      g = p;
      b = q;
      break;
  }

  const rr = Math.round(r * 255);
  const gg = Math.round(g * 255);
  const bb = Math.round(b * 255);
  return `rgba(${rr},${gg},${bb},${a})`;
}

function lerp(a: number, b: number, t: number): number {
  return a + (b - a) * t;
}

function helixPoint(
  t: number,
  phase: number,
  cx: number,
  top: number,
  height: number,
  amp: number,
  turns: number
): HelixPoint {
  const y = top + t * height;
  const ang = TAU * turns * t + phase;
  const x = cx + amp * Math.cos(ang);
  const z = Math.sin(ang);
  return { x, y, z, ang };
}

function drawGlowLine(
  ctx: CanvasRenderingContext2D,
  x1: number,
  y1: number,
  x2: number,
  y2: number,
  color: string,
  coreWidth: number,
  glowWidth: number,
  glowAlpha: number
): void {
  // glow
  ctx.save();
  ctx.lineCap = "round";
  ctx.lineJoin = "round";
  ctx.globalAlpha = glowAlpha;
  ctx.strokeStyle = color;
  ctx.lineWidth = glowWidth;
  ctx.beginPath();
  ctx.moveTo(x1, y1);
  ctx.lineTo(x2, y2);
  ctx.stroke();
  ctx.restore();

  // core
  ctx.save();
  ctx.lineCap = "round";
  ctx.lineJoin = "round";
  ctx.globalAlpha = 1;
  ctx.strokeStyle = color;
  ctx.lineWidth = coreWidth;
  ctx.beginPath();
  ctx.moveTo(x1, y1);
  ctx.lineTo(x2, y2);
  ctx.stroke();
  ctx.restore();
}

function drawGlowDot(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  r: number,
  color: string
): void {
  // outer glow
  ctx.save();
  ctx.globalAlpha = 0.18;
  ctx.fillStyle = color;
  ctx.beginPath();
  ctx.arc(x, y, r * 2.4, 0, TAU);
  ctx.fill();
  ctx.restore();

  // core
  ctx.save();
  ctx.globalAlpha = 0.95;
  ctx.fillStyle = color;
  ctx.beginPath();
  ctx.arc(x, y, r, 0, TAU);
  ctx.fill();
  ctx.restore();
}

function drawBackground(ctx: CanvasRenderingContext2D, w: number, h: number): void {
  const g = ctx.createRadialGradient(
    w * 0.55,
    h * 0.45,
    Math.min(w, h) * 0.08,
    w * 0.55,
    h * 0.45,
    Math.min(w, h) * 0.75
  );
  g.addColorStop(0, "#104c4b");
  g.addColorStop(0.45, "#062d2e");
  g.addColorStop(1, "#01090a");

  ctx.fillStyle = g;
  ctx.fillRect(0, 0, w, h);

  ctx.save();
  ctx.globalAlpha = 0.22;
  ctx.fillStyle = "black";
  ctx.beginPath();
  ctx.arc(w / 2, h / 2, Math.min(w, h) * 0.65, 0, TAU);
  ctx.fill();
  ctx.restore();
}

function setup(): void {
  if (!canvas) throw new Error("Canvas not found");
  if (!ctx) throw new Error("Context not found");

  const W = canvas.width;
  const H = canvas.height;

  const cx = W / 2;
  const top = H * 0.12;
  const height = H * 0.76;

  const amp = Math.min(W, H) * 0.14;
  const turns = 4;
  const ribCount = 44;
  const backboneSamples = 150;
  const phaseOffset = Math.PI;

  const start = performance.now();

  function frame(now: number): void {
    const time = (now - start) / 1000;

    // background
    drawBackground(ctx, W, H);

    // apply 45° tilt to the whole DNA
    ctx.save();
    ctx.translate(W / 2, H / 2);
    ctx.rotate(-Math.PI / 4);
    ctx.translate(-W / 2, -H / 2);

    const phaseA = time * 1.55;
    const phaseB = phaseA + phaseOffset;

    // ribs, sort by depth for a simple front/back cue
    const ribs: Array<{ A: HelixPoint; B: HelixPoint; z: number; t: number }> = [];
    for (let i = 0; i < ribCount; i++) {
      const t = i / (ribCount - 1);
      const A = helixPoint(t, phaseA, cx, top, height, amp, turns);
      const B = helixPoint(t, phaseB, cx, top, height, amp, turns);
      ribs.push({ A, B, z: (A.z + B.z) / 2, t });
    }
    ribs.sort((r1, r2) => r1.z - r2.z);

    // draw ribs
    for (const r of ribs) {
      const depth = (r.z + 1) / 2; // 0..1
      const hue = (r.t * 0.9 + time * 0.16) % 1;
      const alpha = lerp(0.22, 0.85, depth);
      const color = hsvToRgba(hue, 0.92, 1.0, alpha);

      const coreW = lerp(2.0, 3.3, depth);
      const glowW = lerp(7.0, 12.0, depth);
      const glowA = lerp(0.08, 0.18, depth);

      drawGlowLine(ctx, r.A.x, r.A.y, r.B.x, r.B.y, color, coreW, glowW, glowA);
      drawGlowDot(ctx, r.A.x, r.A.y, lerp(2.2, 4.0, depth), color);
      drawGlowDot(ctx, r.B.x, r.B.y, lerp(2.2, 4.0, depth), color);
    }

    // backbones
    function drawBackbone(phase: number, hueShift: number): void {
      for (let i = 0; i < backboneSamples - 1; i++) {
        const t1 = i / (backboneSamples - 1);
        const t2 = (i + 1) / (backboneSamples - 1);

        const P1 = helixPoint(t1, phase, cx, top, height, amp, turns);
        const P2 = helixPoint(t2, phase, cx, top, height, amp, turns);

        const depth = (P1.z + 1) / 2;
        const hue = (t1 * 0.85 - time * 0.12 + hueShift) % 1;
        const alpha = lerp(0.18, 0.9, depth);
        const color = hsvToRgba(hue, 0.85, 1.0, alpha);

        const coreW = lerp(2.4, 3.6, depth);
        const glowW = lerp(9.0, 14.0, depth);
        const glowA = lerp(0.08, 0.2, depth);

        drawGlowLine(ctx, P1.x, P1.y, P2.x, P2.y, color, coreW, glowW, glowA);
      }
    }

    drawBackbone(phaseA, 0.02);
    drawBackbone(phaseB, 0.55);

    ctx.restore();
    ctx.save();
    ctx.globalAlpha = 0.85;
    ctx.fillStyle = "rgba(255,255,255,0.85)";
    ctx.font = "16px sans-serif";
    ctx.fillText("DNA Double Helix)", 12, 22);
    ctx.restore();

    requestAnimationFrame(frame);
  }

  requestAnimationFrame(frame);
}

window.addEventListener("load", setup);

// 2026 Workbook
