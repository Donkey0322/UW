// In Class Activity 2: Solar System
//
// Student: Yun-Chen Lee
// Student: ylee965
// AI Use Disclosure: ask ai for the glow effect
//

const canvas = document.getElementById("myCanvas");
const ctx = canvas.getContext("2d");

// You should know what to do from here!
canvas.style.backgroundColor = "black";

let planets = [
  {
    angle: 0,
    distance: 120,
    radius: 15,
    color: "blue",
    speed: 0.01,
    moons: [
      {
        angle: 0,
        distance: 40,
        radius: 5,
        color: "gray",
        speed: 0.05,
      },
    ],
  },
  {
    angle: 0,
    distance: 200,
    radius: 18,
    color: "green",
    speed: 0.004,
    moons: [
      {
        angle: 0,
        distance: 35,
        radius: 5,
        color: "white",
        speed: 0.03,
      },
      {
        angle: 0,
        distance: 55,
        radius: 4,
        color: "lightgray",
        speed: 0.02,
      },
    ],
  },
];

function drawStar(ctx) {
  ctx.translate(canvas.width / 2, canvas.height / 2);

  // Glow effect
  let gradient = ctx.createRadialGradient(0, 0, 10, 0, 0, 70);
  gradient.addColorStop(0, "rgba(255, 200, 0, 1)");
  gradient.addColorStop(0.4, "rgba(255, 140, 0, 0.6)");
  gradient.addColorStop(1, "rgba(255, 140, 0, 0)");

  ctx.fillStyle = gradient;
  ctx.beginPath();
  ctx.arc(0, 0, 70, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = "orange";
  ctx.beginPath();
  ctx.arc(0, 0, 30, 0, Math.PI * 2);
  ctx.fill();
}

function draw() {
  ctx.clearRect(0, 0, canvas.width, canvas.height);

  ctx.save();

  drawStar(ctx);

  planets.forEach((planet) => {
    ctx.save();
    ctx.rotate(planet.angle);
    ctx.translate(planet.distance, 0);
    ctx.fillStyle = planet.color;
    ctx.beginPath();
    ctx.arc(0, 0, planet.radius, 0, Math.PI * 2);
    ctx.fill();

    planet.moons.forEach((moon) => {
      ctx.save();
      ctx.rotate(moon.angle);
      ctx.translate(moon.distance, 0);
      ctx.fillStyle = moon.color;
      ctx.beginPath();
      ctx.arc(0, 0, moon.radius, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    });

    ctx.restore();

    planet.angle += planet.speed;
    planet.moons.forEach((moon) => {
      moon.angle += moon.speed;
    });
  });

  ctx.restore();

  requestAnimationFrame(draw);
}

draw();
