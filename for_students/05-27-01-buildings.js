// @ts-check

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

const loader = new T.TextureLoader();

const brickTex = loader.load("../textures/brick.png");
const roofTex = loader.load("../textures/roof.png");
const woodTex = loader.load("../textures/wood.png");

brickTex.colorSpace = T.SRGBColorSpace;
roofTex.colorSpace = T.SRGBColorSpace;
woodTex.colorSpace = T.SRGBColorSpace;

export class HouseBuilding extends GrObject {
  constructor(params = {}) {
    const house = new T.Group();

    const bodyMat = new T.MeshStandardMaterial({ map: brickTex });
    const roofMat = new T.MeshStandardMaterial({ map: roofTex });
    const doorMat = new T.MeshStandardMaterial({ map: woodTex });
    const windowMat = new T.MeshStandardMaterial({
      color: "#9fd3ff",
      metalness: 0.1,
      roughness: 0.2,
    });

    // main body
    const body = new T.Mesh(new T.BoxGeometry(2, 1.5, 2), bodyMat);
    body.position.y = 0.75;
    house.add(body);

    // roof
    const roof = new T.Mesh(new T.ConeGeometry(1.55, 0.9, 4), roofMat);
    roof.position.y = 1.9;
    roof.rotation.y = Math.PI / 4;
    house.add(roof);

    // door
    const door = new T.Mesh(new T.BoxGeometry(0.45, 0.8, 0.05), doorMat);
    door.position.set(0, 0.4, 1.03);
    house.add(door);

    // windows
    const w1 = new T.Mesh(new T.BoxGeometry(0.35, 0.35, 0.05), windowMat);
    w1.position.set(-0.55, 0.9, 1.03);
    house.add(w1);

    const w2 = new T.Mesh(new T.BoxGeometry(0.35, 0.35, 0.05), windowMat);
    w2.position.set(0.55, 0.9, 1.03);
    house.add(w2);

    super("HouseBuilding", house);

    const x = params.x ?? 0;
    const y = params.y ?? 0;
    const z = params.z ?? 0;
    const size = params.size ?? 1;

    house.position.set(x, y, z);
    house.scale.set(size, size, size);
  }
}

export class ShopBuilding extends GrObject {
  constructor(params = {}) {
    const shop = new T.Group();

    const wallMat = new T.MeshStandardMaterial({ map: brickTex });
    const roofMat = new T.MeshStandardMaterial({ map: roofTex });
    const doorMat = new T.MeshStandardMaterial({ map: woodTex });
    const signMat = new T.MeshStandardMaterial({ color: "#f4c542" });
    const windowMat = new T.MeshStandardMaterial({
      color: "#a9dcff",
      metalness: 0.1,
      roughness: 0.2,
    });

    // main body
    const body = new T.Mesh(new T.BoxGeometry(2.6, 1.5, 2), wallMat);
    body.position.y = 0.75;
    shop.add(body);

    // flat roof
    const roof = new T.Mesh(new T.BoxGeometry(2.8, 0.22, 2.2), roofMat);
    roof.position.y = 1.6;
    shop.add(roof);

    // sign
    const sign = new T.Mesh(new T.BoxGeometry(1.4, 0.3, 0.08), signMat);
    sign.position.set(0, 1.15, 1.06);
    shop.add(sign);

    // door
    const door = new T.Mesh(new T.BoxGeometry(0.5, 0.85, 0.05), doorMat);
    door.position.set(0, 0.425, 1.03);
    shop.add(door);

    // windows
    const leftWindow = new T.Mesh(
      new T.BoxGeometry(0.45, 0.4, 0.05),
      windowMat,
    );
    leftWindow.position.set(-0.8, 0.9, 1.03);
    shop.add(leftWindow);

    const rightWindow = new T.Mesh(
      new T.BoxGeometry(0.45, 0.4, 0.05),
      windowMat,
    );
    rightWindow.position.set(0.8, 0.9, 1.03);
    shop.add(rightWindow);

    super("ShopBuilding", shop);

    const x = params.x ?? 0;
    const y = params.y ?? 0;
    const z = params.z ?? 0;
    const size = params.size ?? 1;

    shop.position.set(x, y, z);
    shop.scale.set(size, size, size);
  }
}

export class PineTree extends GrObject {
  constructor(params = {}) {
    const tree = new T.Group();

    const trunkMat = new T.MeshStandardMaterial({ color: "#7a4a22" });
    const leafMat = new T.MeshStandardMaterial({ color: "#1f6b2c" });

    const trunk = new T.Mesh(
      new T.CylinderGeometry(0.12, 0.16, 0.9, 12),
      trunkMat,
    );
    trunk.position.y = 0.45;
    tree.add(trunk);

    const leaves = new T.Mesh(new T.ConeGeometry(0.55, 1.5, 10), leafMat);
    leaves.position.y = 1.35;
    tree.add(leaves);

    super("PineTree", tree);

    const x = params.x ?? 0;
    const y = params.y ?? 0;
    const z = params.z ?? 0;
    const size = params.size ?? 1;

    tree.position.set(x, y, z);
    tree.scale.set(size, size, size);
  }
}

export class MarbleSkyscraper extends GrObject {
  constructor(params = {}) {
    const building = new T.Group();

    const loader = new T.TextureLoader();

    const marble = loader.load("../textures/marble.png");
    marble.colorSpace = T.SRGBColorSpace;

    const glass = new T.MeshStandardMaterial({
      color: "#cfefff",
      metalness: 0.3,
      roughness: 0.1,
    });

    const marbleMat = new T.MeshStandardMaterial({
      map: marble,
    });

    const tower = new T.Mesh(new T.BoxGeometry(2, 6, 2), marbleMat);
    tower.position.y = 3;
    building.add(tower);

    const top = new T.Mesh(new T.BoxGeometry(1.4, 2, 1.4), marbleMat);
    top.position.y = 6.5;
    building.add(top);

    const windowStrip = new T.Mesh(new T.BoxGeometry(0.6, 4, 0.05), glass);
    windowStrip.position.set(0, 3, 1.01);
    building.add(windowStrip);

    super("MarbleSkyscraper", building);

    const x = params.x ?? 0;
    const z = params.z ?? 0;
    const s = params.size ?? 1;

    building.position.set(x, 0, z);
    building.scale.set(s, s, s);
  }
}
