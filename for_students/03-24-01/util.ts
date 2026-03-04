import type { Point } from "./type.ts";

import { thePoints } from "./constant.js";

export function dist(a: Point, b: Point): number {
  const dx = a[0] - b[0];
  const dy = a[1] - b[1];
  return Math.hypot(dx, dy);
}
export function lerp(a: number, b: number, t: number): number {
  return a + (b - a) * t;
}
export function norm(v: Point): number {
  return Math.hypot(v[0], v[1]);
}

// wrap parameter to the range [0, n)
export function wrapParam(t: number): number {
  const n = thePoints.length;
  if (n <= 0) return 0;
  t = t % n;
  if (t < 0) t += n;
  return t;
}
