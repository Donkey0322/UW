export type Context = CanvasRenderingContext2D;
export type Point = [number, number];
export type EvalFn = (t: number) => { pos: Point; tan: Point };
