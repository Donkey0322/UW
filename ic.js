// In Class Activity 4: Three Practice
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
camera.position.z=10;

// Add some lights!

// I will put a coordinate system at the origin, just for reference
// student can remove this
// Axes helpers are handy because the can be seen without 
scene.add(new T.AxesHelper());

// a test cube - student should remove this!
let test = new T.Mesh(new T.BoxGeometry(1,1,1), new T.MeshBasicMaterial({color:"blue"}));
scene.add(test);


// At the end, we need to draw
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