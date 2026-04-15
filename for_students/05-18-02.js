// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";

const loader = new T.TextureLoader();

function loadTexture(path) {
  const tex = loader.load(
    path,
    () => console.log("loaded:", path),
    undefined,
    (err) => console.error("texture load failed:", path, err),
  );
  tex.colorSpace = T.SRGBColorSpace;
  return tex;
}

class RealLaptop extends GrObject {
  constructor() {
    const group = new T.Group();
    super("RealLaptop", group);

    const screenTexture = loadTexture("../images/laptop-screen.jpg");

    const baseMaterials = [
      new T.MeshStandardMaterial({ color: "#888888" }), // px
      new T.MeshStandardMaterial({ color: "#888888" }), // nx
      new T.MeshStandardMaterial({ color: "#555555" }), // ny
      new T.MeshStandardMaterial({ color: "#777777" }), // pz
      new T.MeshStandardMaterial({ color: "#777777" }), // nz
    ];

    const base = new T.Mesh(new T.BoxGeometry(3.2, 0.18, 2.2), baseMaterials);
    base.position.y = 0.09;
    group.add(base);

    // touchpad
    const touchpad = new T.Mesh(
      new T.BoxGeometry(0.75, 0.01, 0.5),
      new T.MeshStandardMaterial({ color: "#bdbdbd" }),
    );
    touchpad.position.set(0, 0.185, 0.45);
    group.add(touchpad);

    // hinge group
    const hinge = new T.Group();
    hinge.position.set(0, 0.18, -1.05);
    group.add(hinge);

    // lid
    const lidMaterials = [
      new T.MeshStandardMaterial({ color: "#888888" }), // px
      new T.MeshStandardMaterial({ color: "#888888" }), // nx
      new T.MeshStandardMaterial({ color: "#888888" }), // py
      new T.MeshStandardMaterial({ map: screenTexture }), // ny
      new T.MeshStandardMaterial({ color: "#777777" }), // pz
      new T.MeshStandardMaterial({ color: "#777777" }), // nz
    ];

    const lid = new T.Mesh(new T.BoxGeometry(3.2, 0.12, 2.1), lidMaterials);

    lid.position.set(0, 1.0, 0);
    lid.rotation.x = -1.15;
    hinge.add(lid);

    // little hinges
    const hingeMat = new T.MeshStandardMaterial({ color: "#666666" });

    const h1 = new T.Mesh(
      new T.CylinderGeometry(0.04, 0.04, 0.35, 16),
      hingeMat,
    );
    h1.rotation.z = Math.PI / 2;
    h1.position.set(-0.9, 0, 0);
    group.add(h1);

    const h2 = new T.Mesh(
      new T.CylinderGeometry(0.04, 0.04, 0.35, 16),
      hingeMat,
    );
    h2.rotation.z = Math.PI / 2;
    h2.position.set(0.9, 0, 0);
    group.add(h2);

    group.position.set(0, 0, 0);
    group.rotation.y = Math.PI / 8;

    this.lid = lid;
    this.t = 0;
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    this.lid.rotation.x = -1.15 + 0.03 * Math.sin(this.t * 1.2);
  }
}

let parentOfCanvas = document.getElementById("div1");
let world = new GrWorld({
  where: parentOfCanvas,
  groundplanesize: 10,
});

world.add(new RealLaptop());
world.go();
