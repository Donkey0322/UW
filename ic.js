// In Class Activity 1: Make a Snowman
//
// Student: ylee965
const canvas = document.getElementById('myCanvas');

// You should know what to do from here!
const ctx = canvas.getContext('2d');

ctx.clearRect(0, 0, canvas.width, canvas.height);

function drawCircle(ctx, x, y, radius, fillStyle = 'white', strokeStyle = 'black', lineWidth = 1) {
    ctx.beginPath();
    ctx.arc(x, y, radius, 0, Math.PI * 2);
    ctx.fillStyle = fillStyle;
    ctx.fill();
    ctx.lineWidth = lineWidth;
    ctx.strokeStyle = strokeStyle;
    ctx.stroke();
}
  
function drawSnowman(ctx, baseX, baseY, scale = 1, opts = {}) {
    const {
      eyeColor = 'black',
      scarfColor = 'orange',
      armColor = '#5b3a1b'
    } = opts;
  
    const X = (dx) => baseX + dx * scale;
    const Y = (dy) => baseY + dy * scale;
    const S = (v) => v * scale;
  
    drawCircle(ctx, X(0), Y(0), S(60), "white", 'black', S(1));
    drawCircle(ctx, X(0), Y(-80), S(45), "white", 'black', S(1));
    drawCircle(ctx, X(0), Y(-140), S(30), "white", 'black', S(1));

    // eyes
    drawCircle(ctx, X(-10), Y(-145), S(4), eyeColor, eyeColor, S(1));
    drawCircle(ctx, X( 10), Y(-145), S(4), eyeColor, eyeColor, S(1));
  
    // scarf
    ctx.beginPath();
    ctx.rect(X(-35), Y(-125), S(70), S(20));
    ctx.rect(X( 10), Y(-105), S(15), S(40));
    ctx.fillStyle = scarfColor;
    ctx.fill();
  
    // arms
    ctx.strokeStyle = armColor;
    ctx.lineWidth = S(4);
  
    ctx.beginPath();
    ctx.moveTo(X(-40), Y(-80));
    ctx.lineTo(X(-80), Y(-130));
    ctx.stroke();
  
    ctx.beginPath();
    ctx.moveTo(X(40), Y(-80));
    ctx.lineTo(X(80), Y(-130));
    ctx.stroke();
}

ctx.fillStyle = '#f0f8ff';
ctx.beginPath();
ctx.moveTo(0, canvas.height);
ctx.quadraticCurveTo(canvas.width / 2, canvas.height - 100, canvas.width, canvas.height);
ctx.fill();

drawSnowman(ctx, canvas.width / 2, 300, 1);
drawSnowman(ctx, canvas.width / 5, 340, 0.6, { scarfColor: 'red' });
drawSnowman(ctx, canvas.width * 4 / 5, 340, 0.6, { scarfColor: 'green' });
