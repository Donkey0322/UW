// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";
import { EXRLoader } from "three/addons/loaders/EXRLoader.js";

let parentOfCanvas = document.getElementById("div1");
let world = new GrWorld({
  where: parentOfCanvas,
  groundplanesize: 14,
});

class RotatingObject extends GrObject {
  /**
   * @param {string} name
   * @param {T.Object3D} obj
   */
  constructor(name, obj) {
    super(name, obj);
    this.obj = obj;
  }

  stepWorld(delta) {
    this.obj.rotateY(delta * 0.001);
  }
}

const ground = new T.Mesh(
  new T.BoxGeometry(14, 0.2, 14),
  new T.MeshStandardMaterial({
    color: "#6c7a5a",
    roughness: 0.95,
    metalness: 0.05,
  }),
);
ground.position.y = -0.1;
world.scene.add(ground);

world.scene.add(new T.AmbientLight("white", 0.6));

const sun = new T.DirectionalLight("white", 1.2);
sun.position.set(5, 8, 3);
world.scene.add(sun);

const sphere = new T.Mesh(
  new T.SphereGeometry(1, 32, 16),
  new T.MeshStandardMaterial({
    color: "#d9e6f2",
    roughness: 0.15,
    metalness: 0.85,
  }),
);
sphere.position.set(-3, 1, 0);
world.add(new RotatingObject("sphere", sphere));

const box = new T.Mesh(
  new T.BoxGeometry(1.8, 1.8, 1.8),
  new T.MeshStandardMaterial({
    color: "#d6b36a",
    roughness: 0.35,
    metalness: 0.4,
  }),
);
box.position.set(0, 0.9, 0);
world.add(new RotatingObject("box", box));

const torus = new T.Mesh(
  new T.TorusKnotGeometry(0.8, 0.28, 100, 16),
  new T.MeshStandardMaterial({
    color: "#b9d9c3",
    roughness: 0.25,
    metalness: 0.7,
  }),
);
torus.position.set(3, 1.2, 0);
world.add(new RotatingObject("torus", torus));

const loader = new EXRLoader();
loader.load("../textures/hdriheaven/rooitou_park_2k.exr", (texture) => {
  texture.mapping = T.EquirectangularReflectionMapping;

  world.scene.background = texture;
  world.scene.environment = texture;
});

world.go();
