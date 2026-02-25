// In Class Activity 3: Cubic Curve Practice
//
// Student: Yun-Chen Lee
// Student: NetID: ylee965
// AI Use Disclosure:
//

const maybeCanvasElement = document.getElementById('myCanvas');
if (!(maybeCanvasElement instanceof HTMLCanvasElement)) {
	throw new Error('Canvas element #myCanvas not found');
}
const canvasElement = /** @type {HTMLCanvasElement} */ (maybeCanvasElement);

/** @type {CanvasRenderingContext2D} */
const ctx = /** @type {CanvasRenderingContext2D} */ (canvasElement.getContext('2d'));
if (!ctx) {
	throw new Error('2D canvas context not available');
}

// Defining a set of points...
const points = [
    [100,350],
    [100,100],
    [150,50],
    [200,100],
    [250,50],
    [300,100],
    [350,50],
    [400,100],
    [450,50],
    [500,100],
    [500,350],
];

// connect the dots
const last=points.length-1;
ctx.beginPath();
ctx.moveTo(...points[last]);
points.forEach(p=>{
    ctx.lineTo(...p)
});
ctx.stroke();

// draw dots at the points
points.forEach((p)=>{
    ctx.beginPath();
    ctx.arc(...p,5,0,Math.PI*2);
    ctx.fill();
});

// Student Code After this...

