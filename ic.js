// In Class Activity 5: Mesh and Texture Practice
//
// Student: Name
// Student: NetID
// AI Use Disclosure:
//

// @ts-check
import * as T from "three";

// get a canvas
let canvas = document.getElementById("myCanvas");
if (!(canvas instanceof HTMLCanvasElement))
  throw new Error("Canvas is not HTML Element");

// use the correct aspect ratio
const aspect = canvas.width / canvas.height;

// set up some three stuff...
let renderer = new T.WebGLRenderer({ canvas: canvas });
let camera = new T.PerspectiveCamera(50, aspect, 0.1, 1000);
let scene = new T.Scene();

// put the camera somewhere (student should change)
// you also might need to aim it
camera.position.z = 10;

// Add some lights!

// I will put a coordinate system at the origin, just for reference
// student can remove this
// Axes helpers are handy because the can be seen without
scene.add(new T.AxesHelper());

// load the texture (async)
// warning: we can do things before the texture loads, but
// we need to make sure that we draw after the texture loads
const loader = new T.TextureLoader();
const texture = await loader.loadAsync("./ic5.png");

// helper: make one square with custom uv
function makeSquare(uvArray) {
  const geometry = new T.BufferGeometry();

  const positions = new Float32Array([
    -1, -1, 0, 1, -1, 0, 1, 1, 0,

    -1, -1, 0, 1, 1, 0, -1, 1, 0,
  ]);

  geometry.setAttribute("position", new T.BufferAttribute(positions, 3));
  geometry.setAttribute(
    "uv",
    new T.BufferAttribute(new Float32Array(uvArray), 2),
  );

  const material = new T.MeshBasicMaterial({
    map: texture,
  });

  return new T.Mesh(geometry, material);
}

// left arrow
const uvLeft = [
  0.5, 1.0, 1.0, 1.0, 1.0, 0.5,

  0.5, 1.0, 1.0, 0.5, 0.5, 0.5,
];

// up arrow
const uvUp = [
  1.0, 1.0, 1.0, 0.5, 0.5, 0.5,

  1.0, 1.0, 0.5, 0.5, 0.5, 1.0,
];

// right arrow
const uvRight = [
  1.0, 0.5, 0.5, 0.5, 0.5, 1.0,

  1.0, 0.5, 0.5, 1.0, 1.0, 1.0,
];

// down arrow
const uvDown = [
  0.5, 0.5, 0.5, 1.0, 1.0, 1.0,

  0.5, 0.5, 1.0, 1.0, 1.0, 0.5,
];

// make 4 squares
const squareUp = makeSquare(uvUp);
squareUp.position.set(-2.5, 2.5, 0);
scene.add(squareUp);

const squareDown = makeSquare(uvDown);
squareDown.position.set(2.5, 2.5, 0);
scene.add(squareDown);

const squareLeft = makeSquare(uvLeft);
squareLeft.position.set(-2.5, -2.5, 0);
scene.add(squareLeft);

const squareRight = makeSquare(uvRight);
squareRight.position.set(2.5, -2.5, 0);
scene.add(squareRight);

renderer.render(scene, camera);

// if you want to animate things, you can change false to true
// and put updates into the animate function
if (false) {
  function animate(time) {
    renderer.render(scene, camera);
    requestAnimationFrame(animate);
  }
  requestAnimationFrame(animate);
}
