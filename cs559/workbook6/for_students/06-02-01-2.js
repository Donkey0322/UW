// @ts-check

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

// define your vehicles here - remember, they need to be imported
// into the "main" program

let vehicleCtr = 0;

export class SimpleTruck extends GrObject {
  constructor(params = {}) {
    let truck = new T.Group();

    // materials
    let bodyMat = new T.MeshStandardMaterial({
      color: "red",
      metalness: 0.3,
      roughness: 0.5,
    });

    let cabinMat = new T.MeshStandardMaterial({
      color: "skyblue",
      metalness: 0.1,
      roughness: 0.2,
    });

    let wheelMat = new T.MeshStandardMaterial({
      color: "black",
      roughness: 0.9,
    });

    let rimMat = new T.MeshStandardMaterial({
      color: "lightgray",
      metalness: 0.8,
      roughness: 0.3,
    });

    let lightMat = new T.MeshStandardMaterial({
      color: "yellow",
      emissive: "gold",
      emissiveIntensity: 0.3,
    });

    // main body
    let body = new T.Mesh(new T.BoxGeometry(3, 0.8, 1.6), bodyMat);
    body.position.y = 0.8;
    truck.add(body);

    // cabin
    let cabin = new T.Mesh(new T.BoxGeometry(1.2, 0.9, 1.4), cabinMat);
    cabin.position.set(0.7, 1.35, 0);
    truck.add(cabin);

    // front hood
    let hood = new T.Mesh(new T.BoxGeometry(1.0, 0.5, 1.5), bodyMat);
    hood.position.set(-1.0, 1.0, 0);
    truck.add(hood);

    // windshield
    let windshield = new T.Mesh(
      new T.BoxGeometry(0.9, 0.45, 1.2),
      new T.MeshStandardMaterial({
        color: "#aee8ff",
        transparent: true,
        opacity: 0.7,
        metalness: 0.1,
        roughness: 0.05,
      }),
    );
    windshield.position.set(0.75, 1.35, 0);
    truck.add(windshield);

    // wheels
    function makeWheel(x, z) {
      let wheelGroup = new T.Group();

      let wheel = new T.Mesh(
        new T.CylinderGeometry(0.35, 0.35, 0.28, 24),
        wheelMat,
      );
      wheel.rotation.x = Math.PI / 2;
      wheelGroup.add(wheel);

      let rim = new T.Mesh(new T.CylinderGeometry(0.18, 0.18, 0.3, 16), rimMat);
      rim.rotation.x = Math.PI / 2;
      wheelGroup.add(rim);

      wheelGroup.position.set(x, 0.35, z);
      return wheelGroup;
    }

    truck.add(makeWheel(-1.0, 0.85));
    truck.add(makeWheel(1.0, 0.85));
    truck.add(makeWheel(-1.0, -0.85));
    truck.add(makeWheel(1.0, -0.85));

    // headlights
    let light1 = new T.Mesh(new T.BoxGeometry(0.15, 0.15, 0.2), lightMat);
    light1.position.set(-1.95, 0.95, 0.45);
    truck.add(light1);

    let light2 = new T.Mesh(new T.BoxGeometry(0.15, 0.15, 0.2), lightMat);
    light2.position.set(-1.95, 0.95, -0.45);
    truck.add(light2);

    // bumper
    let bumper = new T.Mesh(new T.BoxGeometry(0.15, 0.2, 1.5), rimMat);
    bumper.position.set(-1.6, 0.65, 0);
    truck.add(bumper);

    // position/scale
    truck.scale.set(params.size || 1, params.size || 1, params.size || 1);
    truck.position.set(params.x || 0, params.y || 0, params.z || 0);

    super(`SimpleTruck-${vehicleCtr++}`, truck);
  }
}

export class SportsCar extends GrObject {
  constructor(params = {}) {
    let car = new T.Group();
    let tex = new T.TextureLoader().load("./textures/car-paint.jpg");
    tex.colorSpace = T.SRGBColorSpace;

    let bodyMat = new T.MeshStandardMaterial({
      map: tex,
      metalness: 0.7,
      roughness: 0.3,
    });

    let wheelMat = new T.MeshStandardMaterial({
      color: "black",
      roughness: 0.9,
    });

    let rimMat = new T.MeshStandardMaterial({
      color: "silver",
      metalness: 1,
      roughness: 0.3,
    });

    let glassMat = new T.MeshStandardMaterial({
      color: "#aee8ff",
      transparent: true,
      opacity: 0.6,
      roughness: 0.05,
      metalness: 0.2,
    });

    // body
    let body = new T.Mesh(new T.BoxGeometry(3.2, 0.5, 1.4), bodyMat);
    body.position.y = 0.6;
    car.add(body);

    // top
    let top = new T.Mesh(new T.BoxGeometry(1.5, 0.5, 1.2), glassMat);
    top.position.set(0.3, 1.0, 0);
    car.add(top);

    // front
    let front = new T.Mesh(new T.BoxGeometry(1.2, 0.3, 1.4), bodyMat);
    front.position.set(-1.4, 0.75, 0);
    front.rotation.z = -0.2;
    car.add(front);

    // wheels
    function makeWheel(x, z) {
      let g = new T.Group();

      let tire = new T.Mesh(
        new T.CylinderGeometry(0.4, 0.4, 0.3, 24),
        wheelMat,
      );
      tire.rotation.x = Math.PI / 2;
      g.add(tire);

      let rim = new T.Mesh(new T.CylinderGeometry(0.2, 0.2, 0.32, 16), rimMat);
      rim.rotation.x = Math.PI / 2;
      g.add(rim);

      g.position.set(x, 0.35, z);
      return g;
    }

    car.add(makeWheel(-1.2, 0.75));
    car.add(makeWheel(1.2, 0.75));
    car.add(makeWheel(-1.2, -0.75));
    car.add(makeWheel(1.2, -0.75));

    // headlights
    let lightMat = new T.MeshStandardMaterial({
      color: "white",
      emissive: "white",
      emissiveIntensity: 0.6,
    });

    let l1 = new T.Mesh(new T.BoxGeometry(0.2, 0.1, 0.3), lightMat);
    l1.position.set(-2.0, 0.7, 0.4);
    car.add(l1);

    let l2 = new T.Mesh(new T.BoxGeometry(0.2, 0.1, 0.3), lightMat);
    l2.position.set(-2.0, 0.7, -0.4);
    car.add(l2);

    car.scale.set(params.size || 1, params.size || 1, params.size || 1);
    car.position.set(params.x || 0, params.y || 0, params.z || 0);

    super(`SportsCar-${vehicleCtr++}`, car);
  }
}

// 2026 Workbook
