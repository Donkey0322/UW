import { thePoints } from "./constant.js";
/* ----------------- basic vector helpers ----------------- */
export function dist(a, b) {
    const dx = a[0] - b[0];
    const dy = a[1] - b[1];
    return Math.hypot(dx, dy);
}
export function lerp(a, b, t) {
    return a + (b - a) * t;
}
export function norm(v) {
    return Math.hypot(v[0], v[1]);
}
// wrap parameter to the range [0, n)
export function wrapParam(t) {
    const n = thePoints.length;
    if (n <= 0)
        return 0;
    t = t % n;
    if (t < 0)
        t += n;
    return t;
}
