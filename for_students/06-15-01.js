// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";
import * as InputHelpers from "CS559/inputHelpers.js";
import * as Simple from "CS559-Framework/SimpleObjects.js";

/**
 *
 * @param {GrObject} obj
 * @param {number} [speed=1] - rotations per second
 */
function spinY(obj, speed = 1) {
  obj.stepWorld = function (delta, timeOfDay) {
    obj.objects.forEach((obj) =>
      obj.rotateY(((speed * delta) / 1000) * Math.PI),
    );
  };
  return obj;
}

async function test() {
  let parentOfCanvas = document.getElementById("div1");
  let world = await GrWorld.new({ where: parentOfCanvas });

  /**
   * Some Stuff in the world to cast and receive shadows
   */
  // a high object to cast shadows on lower objects
  let gr = new T.Group();
  let mat = new T.MeshStandardMaterial({ color: "blue" });
  let geom = new T.TorusGeometry();
  let tmesh = new T.Mesh(geom, mat);
  tmesh.rotateX(Math.PI / 2);
  tmesh.scale.set(0.5, 0.5, 0.25);
  tmesh.translateX(-2);
  gr.add(tmesh);
  gr.translateY(3);
  let highobj = new GrObject("high obj", gr);
  spinY(highobj);
  world.add(highobj);

  // some low objects to be shadowed - although these
  // should cast shadows on the ground plane
  world.add(spinY(new Simple.GrCube({ x: -3, y: 1 })));
  world.add(spinY(new Simple.GrTorusKnot({ x: 3, y: 1, size: 0.5 })));

  /**
   * Turn on Shadows - this is the student's job in the assignment
   * Remember to:
   * - make a spotlight and turn on its shadows
   * - have objects (including the ground plane) cast / receive shadows
   * - turn on shadows in the renderer
   *
   * it's about 15 lines (with a recursive "loop" to enable shadows for all objects)
   * but you can also just turn things on as you make objects
   */
  // turn on shadows in renderer
  world.renderer.shadowMap.enabled = true;
  world.renderer.shadowMap.type = T.PCFSoftShadowMap;

  // make a spotlight
  let spotlight = new T.SpotLight("white", 500);
  spotlight.position.set(0, 8, 6);
  spotlight.target.position.set(0, 0, 0);
  spotlight.castShadow = true;

  spotlight.angle = Math.PI / 5;
  spotlight.penumbra = 0.3;
  spotlight.decay = 1;
  spotlight.distance = 20;

  spotlight.shadow.mapSize.width = 2048;
  spotlight.shadow.mapSize.height = 2048;
  spotlight.shadow.camera.near = 0.5;
  spotlight.shadow.camera.far = 30;

  world.scene.add(spotlight);
  world.scene.add(spotlight.target);

  // make all objects cast and receive shadows
  world.objects.forEach((grobj) => {
    grobj.objects.forEach((obj) => {
      obj.traverse((child) => {
        if (child instanceof T.Mesh) {
          child.castShadow = true;
          child.receiveShadow = true;
        }
      });
    });
  });

  // ground should receive shadows
  world.scene.traverse((child) => {
    if (child instanceof T.Mesh) {
      child.receiveShadow = true;
    }
  });

  world.go();
}
await test();

// 2026 Workbook
