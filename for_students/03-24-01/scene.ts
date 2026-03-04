import type { Context } from "./type.js";
import type { Arc } from "./arc.js";
import type { EvalFn } from "./type.js";

function drawTree(ctx: Context, x: number, y: number) {
  ctx.fillStyle = "#5b3a1a";
  ctx.fillRect(x - 2, y, 4, 12);

  ctx.beginPath();
  ctx.fillStyle = "#2f8f2f";
  ctx.arc(x, y, 10, 0, Math.PI * 2);
  ctx.fill();
}

export function drawTrees(ctx: Context, arc: Arc, evalFn: EvalFn) {
  const spacing = 120;

  for (let s = 0; s < arc.totalLength; s += spacing) {
    const t = arc.tAtArcLength(s);
    const { pos, tan } = evalFn(t);

    const L = Math.hypot(tan[0], tan[1]);
    if (L === 0) continue;

    const nx = -tan[1] / L;
    const ny = tan[0] / L;

    const x = pos[0] + nx * 40;
    const y = pos[1] + ny * 40;

    drawTree(ctx, x, y);
  }
}
