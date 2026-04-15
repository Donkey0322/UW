// @ts-check

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

function degreesToRadians(deg) {
  return (deg * Math.PI) / 180;
}

let craneObCtr = 0;

// A simple crane
/**
 * @typedef CraneProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrCrane extends GrObject {
  /**
   * @param {CraneProperties} params
   */
  constructor(params = {}) {
    let crane = new T.Group();

    let exSettings = {
      steps: 2,
      depth: 0.5,
      bevelEnabled: false,
    };

    // first, we define the base of the crane.
    // Just draw a curve for the shape, then use three's "ExtrudeGeometry"
    // to create the shape itself.
    /**@type T.Shape */
    let base_curve = new T.Shape();
    base_curve.moveTo(-0.5, 0);
    base_curve.lineTo(-0.5, 2);
    base_curve.lineTo(-0.25, 2.25);
    base_curve.lineTo(-0.25, 5);
    base_curve.lineTo(-0.2, 5);
    base_curve.lineTo(-0.2, 5.5);
    base_curve.lineTo(0.2, 5.5);
    base_curve.lineTo(0.2, 5);
    base_curve.lineTo(0.25, 5);
    base_curve.lineTo(0.25, 2.25);
    base_curve.lineTo(0.5, 2);
    base_curve.lineTo(0.5, 0);
    base_curve.lineTo(-0.5, 0);
    let base_geom = new T.ExtrudeGeometry(base_curve, exSettings);
    let crane_mat = new T.MeshStandardMaterial({
      color: "yellow",
      metalness: 0.5,
      roughness: 0.7,
    });
    let base = new T.Mesh(base_geom, crane_mat);
    crane.add(base);
    base.translateZ(-0.25);

    // Use a similar process to create the cross-arm.
    // Note, we create a group for the arm, and move it to the proper position.
    // This ensures rotations will behave nicely,
    // and we just have that one point to work with for animation/sliders.
    let arm_group = new T.Group();
    crane.add(arm_group);
    arm_group.translateY(4.5);
    let arm_curve = new T.Shape();
    arm_curve.moveTo(-1.5, 0);
    arm_curve.lineTo(-1.5, 0.25);
    arm_curve.lineTo(-0.5, 0.5);
    arm_curve.lineTo(4, 0.4);
    arm_curve.lineTo(4, 0);
    arm_curve.lineTo(-1.5, 0);
    let arm_geom = new T.ExtrudeGeometry(arm_curve, exSettings);
    let arm = new T.Mesh(arm_geom, crane_mat);
    arm_group.add(arm);
    arm.translateZ(-0.25);

    // Finally, add the hanging "wire" for the crane arm,
    // which is what carries materials in a real crane.
    // The extrusion makes this not look very wire-like, but that's fine for what we're doing.
    let wire_group = new T.Group();
    arm_group.add(wire_group);
    wire_group.translateX(3);
    let wire_curve = new T.Shape();
    wire_curve.moveTo(-0.25, 0);
    wire_curve.lineTo(-0.25, -0.25);
    wire_curve.lineTo(-0.05, -0.3);
    wire_curve.lineTo(-0.05, -3);
    wire_curve.lineTo(0.05, -3);
    wire_curve.lineTo(0.05, -0.3);
    wire_curve.lineTo(0.25, -0.25);
    wire_curve.lineTo(0.25, 0);
    wire_curve.lineTo(-0.25, 0);
    let wire_geom = new T.ExtrudeGeometry(wire_curve, exSettings);
    let wire_mat = new T.MeshStandardMaterial({
      color: "#888888",
      metalness: 0.6,
      roughness: 0.3,
    });
    let wire = new T.Mesh(wire_geom, wire_mat);
    wire_group.add(wire);
    wire.translateZ(-0.25);

    // note that we have to make the Object3D before we can call
    // super and we have to call super before we can use this
    // This is also where we define parameters for UI sliders.
    // These have format "name," "min", "max", "starting value."
    // Sliders are standardized to have 30 "steps" per slider,
    // so if your starting value does not fall on one of the 30 steps,
    // the starting value in the UI may be slightly different from the starting value you gave.
    super(`Crane-${craneObCtr++}`, crane, [
      ["x", -4, 4, 0],
      ["z", -4, 4, 0],
      ["theta", 0, 360, 0],
      ["wire", 1, 3.5, 2],
      ["arm_rotation", 0, 360, 0],
    ]);
    // Here, we store the crane, arm, and wire groups as part of the "GrCrane" object.
    // This allows us to modify transforms as part of the update function.
    this.whole_ob = crane;
    this.arm = arm_group;
    this.wire = wire_group;

    // put the object in its place
    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    crane.scale.set(scale, scale, scale);
  }

  // Wire up the wire position and arm rotation to match parameters,
  // given in the call to "super" above.
  update(paramValues) {
    this.whole_ob.position.x = paramValues[0];
    this.whole_ob.position.z = paramValues[1];
    this.whole_ob.rotation.y = degreesToRadians(paramValues[2]);
    this.wire.position.x = paramValues[3];
    this.arm.rotation.y = degreesToRadians(paramValues[4]);
  }
}

let excavatorObCtr = 0;

// A simple excavator
/**
 * @typedef ExcavatorProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrExcavator extends GrObject {
  /**
   * @param {ExcavatorProperties} params
   */
  constructor(params = {}) {
    let excavator = new T.Group();

    let exSettings = {
      steps: 2,
      depth: 0.4,
      bevelEnabled: true,
      bevelThickness: 0.2,
      bevelSize: 0.1,
      bevelSegments: 2,
    };

    // As with the crane, we define the base (treads) of the excavator.
    // We draw a line, then extrude the line with ExtrudeGeometry,
    // to get the "cutout" style object.
    // Note, for this object, we translate each piece by 0.25 on the negative x-axis.
    // This makes rotation about the y-axis work nicely
    // (since the extrusion happens along +z, a y-rotation goes around an axis on the back face of the piece,
    //  rather than an axis through the center of the piece).
    /**@type T.Shape */
    let base_curve = new T.Shape();
    base_curve.moveTo(-1, 0);
    base_curve.lineTo(-1.2, 0.2);
    base_curve.lineTo(-1.2, 0.4);
    base_curve.lineTo(-1, 0.6);
    base_curve.lineTo(1, 0.6);
    base_curve.lineTo(1.2, 0.4);
    base_curve.lineTo(1.2, 0.2);
    base_curve.lineTo(1, 0);
    base_curve.lineTo(-1, 0);
    let base_geom = new T.ExtrudeGeometry(base_curve, exSettings);
    let excavator_mat = new T.MeshStandardMaterial({
      color: "yellow",
      metalness: 0.5,
      roughness: 0.7,
    });
    let base = new T.Mesh(base_geom, excavator_mat);
    excavator.add(base);
    base.translateZ(-0.2);

    // We'll add the "pedestal" piece for the cab of the excavator to sit on.
    // It can be considered a part of the treads, to some extent,
    // so it doesn't need a group of its own.
    let pedestal_curve = new T.Shape();
    pedestal_curve.moveTo(-0.35, 0);
    pedestal_curve.lineTo(-0.35, 0.25);
    pedestal_curve.lineTo(0.35, 0.25);
    pedestal_curve.lineTo(0.35, 0);
    pedestal_curve.lineTo(-0.35, 0);
    let pedestal_geom = new T.ExtrudeGeometry(pedestal_curve, exSettings);
    let pedestal = new T.Mesh(pedestal_geom, excavator_mat);
    excavator.add(pedestal);
    pedestal.translateY(0.6);
    pedestal.translateZ(-0.2);

    // For the cab, we create a new group, since the cab should be able to spin on the pedestal.
    let cab_group = new T.Group();
    excavator.add(cab_group);
    cab_group.translateY(0.7);
    let cab_curve = new T.Shape();
    cab_curve.moveTo(-1, 0);
    cab_curve.lineTo(1, 0);
    cab_curve.lineTo(1.2, 0.35);
    cab_curve.lineTo(1, 0.75);
    cab_curve.lineTo(0.25, 0.75);
    cab_curve.lineTo(0, 1.5);
    cab_curve.lineTo(-0.8, 1.5);
    cab_curve.lineTo(-1, 1.2);
    cab_curve.lineTo(-1, 0);
    let cab_geom = new T.ExtrudeGeometry(cab_curve, exSettings);
    let cab = new T.Mesh(cab_geom, excavator_mat);
    cab_group.add(cab);
    cab.translateZ(-0.2);

    // Next up is the first part of the bucket arm.
    // In general, each piece is just a series of line segments,
    // plus a bit of extra to get the geometry built and put into a group.
    // We always treat the group as the "pivot point" around which the object should rotate.
    // It is helpful to draw the lines for extrusion with the zero at our desired "pivot point."
    // This minimizes the fiddling needed to get the piece placed correctly relative to its parent's origin.
    // The remaining few pieces are very similar to the arm piece.
    let arm_group = new T.Group();
    cab_group.add(arm_group);
    arm_group.position.set(-0.8, 0.5, 0);
    let arm_curve = new T.Shape();
    arm_curve.moveTo(-2.25, 0);
    arm_curve.lineTo(-2.35, 0.15);
    arm_curve.lineTo(-1, 0.5);
    arm_curve.lineTo(0, 0.25);
    arm_curve.lineTo(-0.2, 0);
    arm_curve.lineTo(-1, 0.3);
    arm_curve.lineTo(-2.25, 0);
    let arm_geom = new T.ExtrudeGeometry(arm_curve, exSettings);
    let arm_mat = new T.MeshStandardMaterial({
      color: "#888888",
      metalness: 0.6,
      roughness: 0.3,
    });
    let arm = new T.Mesh(arm_geom, arm_mat);
    arm_group.add(arm);
    arm.translateZ(-0.2);

    let forearm_group = new T.Group();
    arm_group.add(forearm_group);
    forearm_group.position.set(-2.1, 0, 0);
    let forearm_curve = new T.Shape();
    forearm_curve.moveTo(-1.5, 0);
    forearm_curve.lineTo(-1.5, 0.1);
    forearm_curve.lineTo(0, 0.15);
    forearm_curve.lineTo(0.15, 0);
    forearm_curve.lineTo(-1.5, 0);
    let forearm_geom = new T.ExtrudeGeometry(forearm_curve, exSettings);
    let forearm = new T.Mesh(forearm_geom, arm_mat);
    forearm_group.add(forearm);
    forearm.translateZ(-0.2);

    let bucket_group = new T.Group();
    forearm_group.add(bucket_group);
    bucket_group.position.set(-1.4, 0, 0);
    let bucket_curve = new T.Shape();
    bucket_curve.moveTo(-0.25, -0.9);
    bucket_curve.lineTo(-0.5, -0.5);
    bucket_curve.lineTo(-0.45, -0.3);
    bucket_curve.lineTo(-0.3, -0.2);
    bucket_curve.lineTo(-0.15, 0);
    bucket_curve.lineTo(0.1, 0);
    bucket_curve.lineTo(0.05, -0.2);
    bucket_curve.lineTo(0.5, -0.7);
    bucket_curve.lineTo(-0.25, -0.9);
    let bucket_geom = new T.ExtrudeGeometry(bucket_curve, exSettings);
    let bucket = new T.Mesh(bucket_geom, arm_mat);
    bucket_group.add(bucket);
    bucket.translateZ(-0.2);

    // note that we have to make the Object3D before we can call
    // super and we have to call super before we can use this
    // The parameters for sliders are also defined here.
    super(`Excavator-${excavatorObCtr++}`, excavator, [
      ["x", -10, 10, 0],
      ["z", -10, 10, 0],
      ["theta", 0, 360, 0],
      ["spin", 0, 360, 0],
      ["arm_rotate", 0, 50, 45],
      ["forearm_rotate", 0, 90, 45],
      ["bucket_rotate", -90, 45, 0],
    ]);
    // As with the crane, we save the "excavator" group as the "whole object" of the GrExcavator class.
    // We also save the groups of each object that may be manipulated by the UI.
    this.whole_ob = excavator;
    this.cab = cab_group;
    this.arm = arm_group;
    this.forearm = forearm_group;
    this.bucket = bucket_group;

    // put the object in its place
    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    excavator.scale.set(scale, scale, scale);
  }

  // As with the crane, we wire up each saved group with the appropriate parameter defined in the "super" call.
  // Note, with the forearm, there is an extra bit of rotation added, which allows us to create a rotation offset,
  // while maintaining a nice 0-90 range for the slider itself.
  update(paramValues) {
    this.whole_ob.position.x = paramValues[0];
    this.whole_ob.position.z = paramValues[1];
    this.whole_ob.rotation.y = degreesToRadians(paramValues[2]);
    this.cab.rotation.y = degreesToRadians(paramValues[3]);
    this.arm.rotation.z = degreesToRadians(-paramValues[4]);
    this.forearm.rotation.z = degreesToRadians(paramValues[5]) + Math.PI / 16;
    this.bucket.rotation.z = degreesToRadians(paramValues[6]);
  }
}

let dumpTruckObCtr = 0;

/**
 * @typedef DumpTruckProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrDumpTruck extends GrObject {
  /**
   * @param {DumpTruckProperties} params
   */
  constructor(params = {}) {
    let truck = new T.Group();

    let bodyMat = new T.MeshStandardMaterial({
      color: "#d62828",
      metalness: 0.4,
      roughness: 0.6,
    });
    let bedMat = new T.MeshStandardMaterial({
      color: "#f77f00",
      metalness: 0.5,
      roughness: 0.5,
    });
    let wheelMat = new T.MeshStandardMaterial({
      color: "#222222",
      metalness: 0.2,
      roughness: 0.9,
    });
    let rimMat = new T.MeshStandardMaterial({
      color: "#aaaaaa",
      metalness: 0.8,
      roughness: 0.2,
    });

    // main body
    let body = new T.Mesh(new T.BoxGeometry(2.8, 0.8, 1.6), bodyMat);
    body.position.set(0, 0.8, 0);
    truck.add(body);

    // cab
    let cab = new T.Mesh(new T.BoxGeometry(1.1, 1.0, 1.5), bodyMat);
    cab.position.set(1.0, 1.3, 0);
    truck.add(cab);

    // windshield
    let windshield = new T.Mesh(
      new T.BoxGeometry(0.15, 0.55, 1.3),
      new T.MeshStandardMaterial({
        color: "#87ceeb",
        metalness: 0.1,
        roughness: 0.2,
      }),
    );
    windshield.position.set(1.45, 1.3, 0);
    truck.add(windshield);

    // dump bed group
    let bedGroup = new T.Group();
    truck.add(bedGroup);
    bedGroup.position.set(-0.6, 1.1, 0);

    let bed = new T.Mesh(new T.BoxGeometry(2.1, 0.7, 1.5), bedMat);
    bed.position.set(-0.15, 0.25, 0);
    bedGroup.add(bed);

    let leftWall = new T.Mesh(new T.BoxGeometry(2.1, 0.45, 0.12), bedMat);
    leftWall.position.set(-0.15, 0.45, 0.69);
    bedGroup.add(leftWall);

    let rightWall = new T.Mesh(new T.BoxGeometry(2.1, 0.45, 0.12), bedMat);
    rightWall.position.set(-0.15, 0.45, -0.69);
    bedGroup.add(rightWall);

    let frontWall = new T.Mesh(new T.BoxGeometry(0.12, 0.45, 1.5), bedMat);
    frontWall.position.set(0.84, 0.45, 0);
    bedGroup.add(frontWall);

    // wheels
    const wheelPositions = [
      [1.0, 0.35, 0.9],
      [1.0, 0.35, -0.9],
      [0.0, 0.35, 0.9],
      [0.0, 0.35, -0.9],
      [-1.1, 0.35, 0.9],
      [-1.1, 0.35, -0.9],
    ];

    wheelPositions.forEach((p) => {
      let wheelGroup = new T.Group();
      wheelGroup.position.set(p[0], p[1], p[2]);
      truck.add(wheelGroup);

      let wheel = new T.Mesh(
        new T.CylinderGeometry(0.32, 0.32, 0.28, 24),
        wheelMat,
      );
      wheel.rotation.z = Math.PI / 2;
      wheelGroup.add(wheel);

      let rim = new T.Mesh(new T.CylinderGeometry(0.14, 0.14, 0.3, 16), rimMat);
      rim.rotation.z = Math.PI / 2;
      wheelGroup.add(rim);
    });

    super(`DumpTruck-${dumpTruckObCtr++}`, truck, [
      ["x", -10, 10, 0],
      ["z", -10, 10, 0],
      ["theta", 0, 360, 0],
      ["dump", 0, 50, 0],
    ]);

    this.whole_ob = truck;
    this.bed = bedGroup;

    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    truck.scale.set(scale, scale, scale);
  }

  update(paramValues) {
    this.whole_ob.position.x = paramValues[0];
    this.whole_ob.position.z = paramValues[1];
    this.whole_ob.rotation.y = degreesToRadians(paramValues[2]);
    this.bed.rotation.z = degreesToRadians(-paramValues[3]);
  }
}

let forkLiftObCtr = 0;

/**
 * @typedef ForkLiftProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrForkLift extends GrObject {
  /**
   * @param {ForkLiftProperties} params
   */
  constructor(params = {}) {
    let forklift = new T.Group();

    let bodyMat = new T.MeshStandardMaterial({
      color: "#f4b400",
      metalness: 0.4,
      roughness: 0.6,
    });
    let darkMat = new T.MeshStandardMaterial({
      color: "#333333",
      metalness: 0.4,
      roughness: 0.7,
    });
    let forkMat = new T.MeshStandardMaterial({
      color: "#777777",
      metalness: 0.8,
      roughness: 0.3,
    });
    let wheelMat = new T.MeshStandardMaterial({
      color: "#1f1f1f",
      metalness: 0.2,
      roughness: 0.9,
    });

    // lower body
    let base = new T.Mesh(new T.BoxGeometry(2.2, 0.7, 1.5), bodyMat);
    base.position.set(0, 0.55, 0);
    forklift.add(base);

    // driver area
    let seatBack = new T.Mesh(new T.BoxGeometry(0.15, 0.8, 0.8), darkMat);
    seatBack.position.set(-0.3, 1.15, 0);
    forklift.add(seatBack);

    let seat = new T.Mesh(new T.BoxGeometry(0.7, 0.12, 0.8), darkMat);
    seat.position.set(-0.6, 0.95, 0);
    forklift.add(seat);

    // overhead guard
    let post1 = new T.Mesh(new T.BoxGeometry(0.1, 1.4, 0.1), darkMat);
    post1.position.set(-0.9, 1.4, 0.55);
    forklift.add(post1);

    let post2 = new T.Mesh(new T.BoxGeometry(0.1, 1.4, 0.1), darkMat);
    post2.position.set(-0.9, 1.4, -0.55);
    forklift.add(post2);

    let post3 = new T.Mesh(new T.BoxGeometry(0.1, 1.4, 0.1), darkMat);
    post3.position.set(0.0, 1.4, 0.55);
    forklift.add(post3);

    let post4 = new T.Mesh(new T.BoxGeometry(0.1, 1.4, 0.1), darkMat);
    post4.position.set(0.0, 1.4, -0.55);
    forklift.add(post4);

    let roof = new T.Mesh(new T.BoxGeometry(1.0, 0.1, 1.3), darkMat);
    roof.position.set(-0.45, 2.1, 0);
    forklift.add(roof);

    // mast
    let mastLeft = new T.Mesh(new T.BoxGeometry(0.12, 2.4, 0.12), darkMat);
    mastLeft.position.set(1.0, 1.55, 0.45);
    forklift.add(mastLeft);

    let mastRight = new T.Mesh(new T.BoxGeometry(0.12, 2.4, 0.12), darkMat);
    mastRight.position.set(1.0, 1.55, -0.45);
    forklift.add(mastRight);

    let mastTop = new T.Mesh(new T.BoxGeometry(0.12, 0.12, 1.02), darkMat);
    mastTop.position.set(1.0, 2.7, 0);
    forklift.add(mastTop);

    // lift group
    let liftGroup = new T.Group();
    forklift.add(liftGroup);
    liftGroup.position.set(1.0, 0.45, 0);

    let carriage = new T.Mesh(new T.BoxGeometry(0.18, 0.5, 0.95), forkMat);
    carriage.position.set(0, 0.5, 0);
    liftGroup.add(carriage);

    let fork1 = new T.Mesh(new T.BoxGeometry(1.0, 0.08, 0.12), forkMat);
    fork1.position.set(0.5, 0.15, 0.28);
    liftGroup.add(fork1);

    let fork2 = new T.Mesh(new T.BoxGeometry(1.0, 0.08, 0.12), forkMat);
    fork2.position.set(0.5, 0.15, -0.28);
    liftGroup.add(fork2);

    // wheels
    const wheels = [
      [-0.7, 0.28, 0.82],
      [-0.7, 0.28, -0.82],
      [0.7, 0.28, 0.78],
      [0.7, 0.28, -0.78],
    ];

    wheels.forEach((p) => {
      let wheel = new T.Mesh(
        new T.CylinderGeometry(0.28, 0.28, 0.22, 24),
        wheelMat,
      );
      wheel.rotation.z = Math.PI / 2;
      wheel.position.set(p[0], p[1], p[2]);
      forklift.add(wheel);
    });

    super(`ForkLift-${forkLiftObCtr++}`, forklift, [
      ["x", -10, 10, 0],
      ["z", -10, 10, 0],
      ["theta", 0, 360, 0],
      ["lift", 0, 1.8, 0.3],
    ]);

    this.whole_ob = forklift;
    this.lift = liftGroup;

    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    forklift.scale.set(scale, scale, scale);
  }

  update(paramValues) {
    this.whole_ob.position.x = paramValues[0];
    this.whole_ob.position.z = paramValues[1];
    this.whole_ob.rotation.y = degreesToRadians(paramValues[2]);
    this.lift.position.y = 0.45 + paramValues[3];
  }
}

let truckCraneObCtr = 0;

/**
 * @typedef TruckCraneProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrTruckCrane extends GrObject {
  /**
   * @param {TruckCraneProperties} params
   */
  constructor(params = {}) {
    let crane = new T.Group();

    let yellowMat = new T.MeshStandardMaterial({
      color: "#f4b400",
      metalness: 0.4,
      roughness: 0.6,
    });
    let darkMat = new T.MeshStandardMaterial({
      color: "#333333",
      metalness: 0.5,
      roughness: 0.7,
    });
    let steelMat = new T.MeshStandardMaterial({
      color: "#888888",
      metalness: 0.8,
      roughness: 0.3,
    });
    let glassMat = new T.MeshStandardMaterial({
      color: "#9ad1ff",
      metalness: 0.1,
      roughness: 0.2,
    });
    let wheelMat = new T.MeshStandardMaterial({
      color: "#1f1f1f",
      metalness: 0.2,
      roughness: 0.9,
    });

    // truck base
    let chassis = new T.Mesh(new T.BoxGeometry(4.8, 0.5, 1.8), darkMat);
    chassis.position.set(0, 0.55, 0);
    crane.add(chassis);

    // cab
    let cab = new T.Mesh(new T.BoxGeometry(1.2, 1.1, 1.6), yellowMat);
    cab.position.set(1.6, 1.1, 0);
    crane.add(cab);

    let windshield = new T.Mesh(new T.BoxGeometry(0.15, 0.65, 1.35), glassMat);
    windshield.position.set(2.18, 1.15, 0);
    crane.add(windshield);

    // rear deck
    let deck = new T.Mesh(new T.BoxGeometry(2.8, 0.35, 1.5), yellowMat);
    deck.position.set(-0.5, 0.95, 0);
    crane.add(deck);

    // wheels
    const wheelPositions = [
      [1.7, 0.28, 1.0],
      [1.7, 0.28, -1.0],
      [0.6, 0.28, 1.0],
      [0.6, 0.28, -1.0],
      [-0.8, 0.28, 1.0],
      [-0.8, 0.28, -1.0],
      [-1.9, 0.28, 1.0],
      [-1.9, 0.28, -1.0],
    ];

    wheelPositions.forEach((p) => {
      let wheel = new T.Mesh(
        new T.CylinderGeometry(0.32, 0.32, 0.28, 24),
        wheelMat,
      );
      wheel.rotation.z = Math.PI / 2;
      wheel.position.set(p[0], p[1], p[2]);
      crane.add(wheel);
    });

    // outriggers group
    let outriggerGroup = new T.Group();
    crane.add(outriggerGroup);
    outriggerGroup.position.set(-0.4, 0.45, 0);

    let outFrontL = new T.Mesh(new T.BoxGeometry(0.9, 0.12, 0.12), steelMat);
    let outFrontR = new T.Mesh(new T.BoxGeometry(0.9, 0.12, 0.12), steelMat);
    let outRearL = new T.Mesh(new T.BoxGeometry(0.9, 0.12, 0.12), steelMat);
    let outRearR = new T.Mesh(new T.BoxGeometry(0.9, 0.12, 0.12), steelMat);

    outFrontL.position.set(0.8, 0, 0.55);
    outFrontR.position.set(0.8, 0, -0.55);
    outRearL.position.set(-0.8, 0, 0.55);
    outRearR.position.set(-0.8, 0, -0.55);

    outriggerGroup.add(outFrontL);
    outriggerGroup.add(outFrontR);
    outriggerGroup.add(outRearL);
    outriggerGroup.add(outRearR);

    // rotating platform
    let turretGroup = new T.Group();
    crane.add(turretGroup);
    turretGroup.position.set(-0.6, 1.2, 0);

    let turretBase = new T.Mesh(
      new T.CylinderGeometry(0.55, 0.65, 0.35, 24),
      darkMat,
    );
    turretBase.rotation.x = Math.PI / 2;
    turretGroup.add(turretBase);

    let turretBody = new T.Mesh(new T.BoxGeometry(1.3, 0.55, 1.0), yellowMat);
    turretBody.position.set(0.2, 0.3, 0);
    turretGroup.add(turretBody);

    // boom pivot group
    let boomPivot = new T.Group();
    turretGroup.add(boomPivot);
    boomPivot.position.set(0.7, 0.45, 0);

    // main boom
    let boom1 = new T.Mesh(new T.BoxGeometry(2.4, 0.22, 0.22), yellowMat);
    boom1.position.set(1.2, 0, 0);
    boomPivot.add(boom1);

    // telescoping boom
    let boom2Group = new T.Group();
    boomPivot.add(boom2Group);
    boom2Group.position.set(2.0, 0, 0);

    let boom2 = new T.Mesh(new T.BoxGeometry(1.8, 0.16, 0.16), steelMat);
    boom2.position.set(0.9, 0, 0);
    boom2Group.add(boom2);

    // hook group
    let hookGroup = new T.Group();
    boom2Group.add(hookGroup);
    hookGroup.position.set(1.8, 0, 0);

    let cable = new T.Mesh(new T.BoxGeometry(0.05, 1.6, 0.05), darkMat);
    cable.position.set(0, -0.8, 0);
    hookGroup.add(cable);

    let hook = new T.Mesh(new T.BoxGeometry(0.22, 0.25, 0.22), steelMat);
    hook.position.set(0, -1.65, 0);
    hookGroup.add(hook);

    super(`TruckCrane-${truckCraneObCtr++}`, crane, [
      ["x", -10, 10, 0],
      ["z", -10, 10, 0],
      ["theta", 0, 360, 0],
      ["spin", 0, 360, 0],
      ["boom_lift", 0, 70, 25],
      ["boom_extend", 0, 2.0, 0.4],
      ["hook_drop", 0.5, 2.2, 1.2],
      ["outriggers", 0, 0.8, 0.2],
    ]);

    this.whole_ob = crane;
    this.turret = turretGroup;
    this.boomPivot = boomPivot;
    this.boom2Group = boom2Group;
    this.hookGroup = hookGroup;
    this.outriggerPieces = [outFrontL, outFrontR, outRearL, outRearR];

    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    crane.scale.set(scale, scale, scale);
  }

  update(paramValues) {
    this.whole_ob.position.x = paramValues[0];
    this.whole_ob.position.z = paramValues[1];
    this.whole_ob.rotation.y = degreesToRadians(paramValues[2]);

    // rotating upper structure
    this.turret.rotation.y = degreesToRadians(paramValues[3]);

    // boom lift
    this.boomPivot.rotation.z = degreesToRadians(paramValues[4]);

    // telescope extension
    this.boom2Group.position.x = 2.0 + paramValues[5];

    // hook drop
    this.hookGroup.children[0].scale.y = paramValues[6] / 1.6;
    this.hookGroup.children[0].position.y = -paramValues[6] / 2;
    this.hookGroup.children[1].position.y = -paramValues[6] - 0.05;

    // outriggers
    this.outriggerPieces[0].scale.z = 1 + paramValues[7] * 4;
    this.outriggerPieces[0].position.z = 0.55 + paramValues[7] / 2;

    this.outriggerPieces[1].scale.z = 1 + paramValues[7] * 4;
    this.outriggerPieces[1].position.z = -0.55 - paramValues[7] / 2;

    this.outriggerPieces[2].scale.z = 1 + paramValues[7] * 4;
    this.outriggerPieces[2].position.z = 0.55 + paramValues[7] / 2;

    this.outriggerPieces[3].scale.z = 1 + paramValues[7] * 4;
    this.outriggerPieces[3].position.z = -0.55 - paramValues[7] / 2;
  }
}
