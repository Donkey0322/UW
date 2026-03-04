/* 03-17-02.js
   Cloud using cubic Beziers.
   G(1) continuity: at the join point J between segment 1 and segment 2,
   the points (seg1_C2, J, seg2_C1) are collinear.
*/
function draw() {
    const canvas = document.getElementById("canvas1");
    if (!(canvas instanceof HTMLCanvasElement))
        throw new Error("Canvas is not HTML Element");
    const ctx = canvas.getContext("2d");
    if (ctx === null)
        throw new Error("Context is not HTML Element");
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    ctx.lineWidth = 5;
    ctx.strokeStyle = "black";
    ctx.fillStyle = "#CCC";
    ctx.lineJoin = "round";
    ctx.lineCap = "round";
    const segments = [
        [
            [40, 120],
            [60, 70], // S1_C2
            [110, 70],
        ],
        [
            [150, 70], // S2_C1
            [170, 90],
            [170, 115],
        ],
        [
            [195, 115],
            [200, 150],
            [170, 155],
        ],
        [
            [175, 180],
            [120, 190],
            [110, 170],
        ],
        [
            [95, 190],
            [55, 185],
            [55, 165],
        ],
        [
            [20, 165],
            [25, 140],
            [60, 140],
        ],
    ];
    const P0 = [60, 140];
    ctx.beginPath();
    ctx.moveTo(P0[0], P0[1]);
    for (const [c1, c2, end] of segments) {
        ctx.bezierCurveTo(c1[0], c1[1], c2[0], c2[1], end[0], end[1]);
    }
    ctx.closePath();
    ctx.strokeStyle = "black";
    ctx.lineWidth = 5;
    ctx.fillStyle = "#CCC";
    ctx.fill();
    ctx.stroke();
}
draw();
