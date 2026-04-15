// @ts-check

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

let simpleRoundaboutObCtr = 0;
// A simple merry-go-round.
/**
 * @typedef SimpleRoundaboutProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrSimpleRoundabout extends GrObject {
  /**
   * @param {SimpleRoundaboutProperties} params
   */
  constructor(params = {}) {
    let simpleRoundabout = new T.Group();

    let base_geom = new T.CylinderGeometry(0.5, 1, 0.5, 16);
    let base_mat = new T.MeshStandardMaterial({
      color: "#888888",
      metalness: 0.5,
      roughness: 0.8,
    });
    let base = new T.Mesh(base_geom, base_mat);
    base.translateY(0.25);
    simpleRoundabout.add(base);

    let platform_geom = new T.CylinderGeometry(2, 1.8, 0.3, 8, 4);
    let platform_mat = new T.MeshStandardMaterial({
      color: "blue",
      metalness: 0.3,
      roughness: 0.6,
    });

    let platform_group = new T.Group();
    base.add(platform_group);
    platform_group.translateY(0.25);
    let platform = new T.Mesh(platform_geom, platform_mat);
    platform_group.add(platform);

    // note that we have to make the Object3D before we can call
    // super and we have to call super before we can use this
    super(`SimpleRoundabout-${simpleRoundaboutObCtr++}`, simpleRoundabout);
    this.whole_ob = simpleRoundabout;
    this.platform = platform_group;

    // put the object in its place
    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    simpleRoundabout.scale.set(scale, scale, scale);
  }
  /**
   * StepWorld method
   * @param {*} delta
   * @param {*} timeOfDay
   */
  stepWorld(delta, timeOfDay) {
    this.platform.rotateY(0.005 * delta);
  }
}

let roundaboutObCtr = 0;
// A colorful merry-go-round, with handles and differently-colored sections.
/**
 * @typedef ColoredRoundaboutProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrColoredRoundabout extends GrObject {
  /**
   * @param {ColoredRoundaboutProperties} params
   */
  constructor(params = {}) {
    let roundabout = new T.Group();

    let base_geom = new T.CylinderGeometry(0.5, 1, 0.5, 16);
    let base_mat = new T.MeshStandardMaterial({
      color: "#888888",
      metalness: 0.5,
      roughness: 0.8,
    });
    let base = new T.Mesh(base_geom, base_mat);
    base.translateY(0.25);
    roundabout.add(base);

    let platform_group = new T.Group();
    base.add(platform_group);
    platform_group.translateY(0.25);

    let section_geom = new T.CylinderGeometry(
      2,
      1.8,
      0.3,
      8,
      4,
      false,
      0,
      Math.PI / 2,
    );
    let section_mat;
    let section;

    let handle_geom = buildHandle();
    let handle_mat = new T.MeshStandardMaterial({
      color: "#999999",
      metalness: 0.8,
      roughness: 0.2,
    });
    let handle;

    // in the loop below, we add four differently-colored sections, with handles,
    // all as part of the platform group.
    let section_colors = ["red", "blue", "yellow", "green"];
    for (let i = 0; i < section_colors.length; i++) {
      section_mat = new T.MeshStandardMaterial({
        color: section_colors[i],
        metalness: 0.3,
        roughness: 0.6,
      });
      section = new T.Mesh(section_geom, section_mat);
      handle = new T.Mesh(handle_geom, handle_mat);
      section.add(handle);
      handle.rotation.set(0, Math.PI / 4, 0);
      handle.translateZ(1.5);
      platform_group.add(section);
      section.rotateY((i * Math.PI) / 2);
    }

    // note that we have to make the Object3D before we can call
    // super and we have to call super before we can use this
    super(`Roundabout-${roundaboutObCtr++}`, roundabout);
    this.whole_ob = roundabout;
    this.platform = platform_group;

    // put the object in its place
    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    roundabout.scale.set(scale, scale, scale);

    // This helper function defines a curve for the merry-go-round's handles,
    // then extrudes a tube along the curve to make the actual handle geometry.
    function buildHandle() {
      /**@type T.CurvePath */
      let handle_curve = new T.CurvePath();
      handle_curve.add(
        new T.LineCurve3(
          new T.Vector3(-0.5, 0, 0),
          new T.Vector3(-0.5, 0.8, 0),
        ),
      );
      handle_curve.add(
        new T.CubicBezierCurve3(
          new T.Vector3(-0.5, 0.8, 0),
          new T.Vector3(-0.5, 1, 0),
          new T.Vector3(0.5, 1, 0),
          new T.Vector3(0.5, 0.8, 0),
        ),
      );
      handle_curve.add(
        new T.LineCurve3(new T.Vector3(0.5, 0.8, 0), new T.Vector3(0.5, 0, 0)),
      );
      return new T.TubeGeometry(handle_curve, 64, 0.1, 8);
    }
  }
  /**
   * StepWorld Method
   * @param {*} delta
   * @param {*} timeOfDay
   */
  stepWorld(delta, timeOfDay) {
    this.platform.rotateY(0.005 * delta);
  }
}

let simpleSwingObCtr = 0;

// A basic, one-seat swingset.
/**
 * @typedef SimpleSwingProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrSimpleSwing extends GrObject {
  /**
   * @param {SimpleSwingProperties} params
   */
  constructor(params = {}) {
    let simpleSwing = new T.Group();
    addPosts(simpleSwing);

    // Here, we create a "hanger" group, which the swing chains will hang from.
    // The "chains" for the simple swing are just a couple thin cylinders.
    let hanger = new T.Group();
    simpleSwing.add(hanger);
    hanger.translateY(1.8);
    let chain_geom = new T.CylinderGeometry(0.05, 0.05, 1.4);
    let chain_mat = new T.MeshStandardMaterial({
      color: "#777777",
      metalness: 0.8,
      roughness: 0.2,
    });
    let l_chain = new T.Mesh(chain_geom, chain_mat);
    let r_chain = new T.Mesh(chain_geom, chain_mat);
    hanger.add(l_chain);
    hanger.add(r_chain);
    l_chain.translateY(-0.75);
    l_chain.translateZ(0.4);
    r_chain.translateY(-0.75);
    r_chain.translateZ(-0.4);

    let seat_group = new T.Group();
    let seat_geom = new T.BoxGeometry(0.4, 0.1, 1);
    let seat_mat = new T.MeshStandardMaterial({
      color: "#554433",
      metalness: 0.1,
      roughness: 0.6,
    });
    let seat = new T.Mesh(seat_geom, seat_mat);
    seat_group.add(seat);
    seat_group.position.set(0, -1.45, 0);
    hanger.add(seat_group);

    // note that we have to make the Object3D before we can call
    // super and we have to call super before we can use this
    super(`SimpleSwing-${simpleSwingObCtr++}`, simpleSwing);
    this.whole_ob = simpleSwing;
    this.hanger = hanger;
    this.seat = seat_group;

    // put the object in its place
    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    simpleSwing.scale.set(scale, scale, scale);

    this.swing_max_rotation = Math.PI / 4;
    this.swing_direction = 1;

    // This helper function creates the 5 posts for a swingset frame,
    // and positions them appropriately.
    function addPosts(group) {
      let post_material = new T.MeshStandardMaterial({
        color: "red",
        metalness: 0.6,
        roughness: 0.5,
      });
      let post_geom = new T.CylinderGeometry(0.1, 0.1, 2, 16);
      let flPost = new T.Mesh(post_geom, post_material);
      group.add(flPost);
      flPost.position.set(0.4, 0.9, 0.9);
      flPost.rotateZ(Math.PI / 8);
      let blPost = new T.Mesh(post_geom, post_material);
      group.add(blPost);
      blPost.position.set(-0.4, 0.9, 0.9);
      blPost.rotateZ(-Math.PI / 8);
      let frPost = new T.Mesh(post_geom, post_material);
      group.add(frPost);
      frPost.position.set(0.4, 0.9, -0.9);
      frPost.rotateZ(Math.PI / 8);
      let brPost = new T.Mesh(post_geom, post_material);
      group.add(brPost);
      brPost.position.set(-0.4, 0.9, -0.9);
      brPost.rotateZ(-Math.PI / 8);
      let topPost = new T.Mesh(post_geom, post_material);
      group.add(topPost);
      topPost.position.set(0, 1.8, 0);
      topPost.rotateX(-Math.PI / 2);
    }
  }
  /* stepWorld method - make the swing swing! */
  stepWorld(delta, timeOfDay) {
    // if we swing too far forward or too far backward, switch directions.
    if (this.hanger.rotation.z >= this.swing_max_rotation)
      this.swing_direction = -1;
    else if (this.hanger.rotation.z <= -this.swing_max_rotation)
      this.swing_direction = 1;
    this.hanger.rotation.z += this.swing_direction * 0.003 * delta;
  }
}

let swingObCtr = 0;

// A more complicated, one-seat swingset.
// This one has actual chain links for its chains,
// and uses a nicer animation to give a more physically-plausible motion.
/**
 * @typedef AdvancedSwingProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrAdvancedSwing extends GrObject {
  /**
   * @param {AdvancedSwingProperties} params
   */
  constructor(params = {}) {
    let swing = new T.Group();
    addPosts(swing);

    let hanger = new T.Group();
    swing.add(hanger);
    hanger.translateY(1.8);
    let l_chain = new T.Group();
    let r_chain = new T.Group();
    hanger.add(l_chain);
    hanger.add(r_chain);
    // after creating chain groups, call the function to add chain links.
    growChain(l_chain, 20);
    growChain(r_chain, 20);
    l_chain.translateZ(0.4);
    r_chain.translateZ(-0.4);

    let seat_group = new T.Group();
    let seat_geom = new T.BoxGeometry(0.4, 0.1, 1);
    let seat_mat = new T.MeshStandardMaterial({
      color: "#554433",
      metalness: 0.1,
      roughness: 0.6,
    });
    let seat = new T.Mesh(seat_geom, seat_mat);
    seat_group.add(seat);
    seat_group.position.set(0, -1.45, 0);
    hanger.add(seat_group);

    // note that we have to make the Object3D before we can call
    // super and we have to call super before we can use this
    super(`Swing-${swingObCtr++}`, swing);
    this.whole_ob = swing;
    this.hanger = hanger;
    this.seat = seat_group;

    // put the object in its place
    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    swing.scale.set(scale, scale, scale);

    this.swing_angle = 0;

    // This helper function creates the 5 posts for a swingset frame,
    // and positions them appropriately.
    function addPosts(group) {
      let post_material = new T.MeshStandardMaterial({
        color: "red",
        metalness: 0.6,
        roughness: 0.5,
      });
      let post_geom = new T.CylinderGeometry(0.1, 0.1, 2, 16);
      let flPost = new T.Mesh(post_geom, post_material);
      group.add(flPost);
      flPost.position.set(0.4, 0.9, 0.9);
      flPost.rotateZ(Math.PI / 8);
      let blPost = new T.Mesh(post_geom, post_material);
      group.add(blPost);
      blPost.position.set(-0.4, 0.9, 0.9);
      blPost.rotateZ(-Math.PI / 8);
      let frPost = new T.Mesh(post_geom, post_material);
      group.add(frPost);
      frPost.position.set(0.4, 0.9, -0.9);
      frPost.rotateZ(Math.PI / 8);
      let brPost = new T.Mesh(post_geom, post_material);
      group.add(brPost);
      brPost.position.set(-0.4, 0.9, -0.9);
      brPost.rotateZ(-Math.PI / 8);
      let topPost = new T.Mesh(post_geom, post_material);
      group.add(topPost);
      topPost.position.set(0, 1.8, 0);
      topPost.rotateX(-Math.PI / 2);
    }

    // Helper function to add "length" number of links to a chain.
    function growChain(group, length) {
      let chain_geom = new T.TorusGeometry(0.05, 0.015);
      let chain_mat = new T.MeshStandardMaterial({
        color: "#777777",
        metalness: 0.8,
        roughness: 0.2,
      });
      let link = new T.Mesh(chain_geom, chain_mat);
      group.add(link);
      for (let i = 0; i < length; i++) {
        let l_next = new T.Mesh(chain_geom, chain_mat);
        l_next.translateY(-0.07);
        link.add(l_next);
        l_next.rotation.set(0, Math.PI / 3, 0);
        link = l_next;
      }
    }
  }
  /**
   * StepWorld method
   * @param {*} delta
   * @param {*} timeOfDay
   */
  stepWorld(delta, timeOfDay) {
    // in this animation, use the sine of the accumulated angle to set current rotation.
    // This means the swing moves faster as it reaches the bottom of a swing,
    // and faster at either end of the swing, like a pendulum should.
    this.swing_angle += 0.005 * delta;
    this.hanger.rotation.z = (Math.sin(this.swing_angle) * Math.PI) / 4;
    this.seat.rotation.z = (Math.sin(this.swing_angle) * Math.PI) / 16;
  }
}

let carouselObCtr = 0;
// A Carousel.
/**
 * @typedef CarouselProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrCarousel extends GrObject {
  /**
   * @param {CarouselProperties} params
   */
  constructor(params = {}) {
    let width = 3;
    let carousel = new T.Group();

    let base_geom = new T.CylinderGeometry(width, width, 1, 32);
    let base_mat = new T.MeshStandardMaterial({
      color: "lightblue",
      metalness: 0.3,
      roughness: 0.8,
    });
    let base = new T.Mesh(base_geom, base_mat);
    base.translateY(0.5);
    carousel.add(base);

    let platform_group = new T.Group();
    base.add(platform_group);
    platform_group.translateY(0.5);

    let platform_geom = new T.CylinderGeometry(
      0.95 * width,
      0.95 * width,
      0.2,
      32,
    );
    let platform_mat = new T.MeshStandardMaterial({
      color: "gold",
      metalness: 0.3,
      roughness: 0.8,
    });
    let platform = new T.Mesh(platform_geom, platform_mat);
    platform_group.add(platform);

    let cpole_geom = new T.CylinderGeometry(0.3 * width, 0.3 * width, 3, 16);
    let cpole_mat = new T.MeshStandardMaterial({
      color: "gold",
      metalness: 0.8,
      roughness: 0.5,
    });
    let cpole = new T.Mesh(cpole_geom, cpole_mat);
    platform_group.add(cpole);
    cpole.translateY(1.5);

    let top_trim = new T.Mesh(platform_geom, platform_mat);
    platform_group.add(top_trim);
    top_trim.translateY(3);

    let opole_geom = new T.CylinderGeometry(0.03 * width, 0.03 * width, 3, 16);
    let opole_mat = new T.MeshStandardMaterial({
      color: "#aaaaaa",
      metalness: 0.8,
      roughness: 0.5,
    });

    let num_poles = 10;
    let poles = [];
    let horses = [];

    for (let i = 0; i < num_poles; i++) {
      let horsePoleGroup = new T.Group();
      platform_group.add(horsePoleGroup);
      horsePoleGroup.rotateY((2 * i * Math.PI) / num_poles);

      let opole = new T.Mesh(opole_geom, opole_mat);
      horsePoleGroup.add(opole);
      opole.position.set(0.8 * width, 1.5, 0);
      poles.push(opole);

      let horseGroup = new T.Group();
      horsePoleGroup.add(horseGroup);
      horseGroup.position.set(0.8 * width, 1.0, 0);

      let horse_mat = new T.MeshStandardMaterial({
        color: i % 2 === 0 ? "white" : "pink",
        metalness: 0.2,
        roughness: 0.7,
      });

      let body = new T.Mesh(new T.BoxGeometry(0.6, 0.35, 0.2), horse_mat);
      horseGroup.add(body);

      let head = new T.Mesh(new T.BoxGeometry(0.2, 0.2, 0.2), horse_mat);
      head.position.set(0.35, 0.15, 0);
      horseGroup.add(head);
      horseGroup.rotation.y = Math.PI / 2;

      let legGeom = new T.BoxGeometry(0.08, 0.35, 0.08);
      for (let lx of [-0.18, 0.18]) {
        for (let lz of [-0.06, 0.06]) {
          let leg = new T.Mesh(legGeom, horse_mat);
          leg.position.set(lx, -0.3, lz);
          horseGroup.add(leg);
        }
      }

      horses.push({
        group: horseGroup,
        phase: (2 * i * Math.PI) / num_poles,
      });
    }

    let roof_geom = new T.ConeGeometry(width, 0.5 * width, 32, 4);
    let roof = new T.Mesh(roof_geom, base_mat);
    carousel.add(roof);
    roof.translateY(4.8);

    super(`Carousel-${carouselObCtr++}`, carousel);
    this.whole_ob = carousel;
    this.platform = platform;
    this.platform_group = platform_group;
    this.poles = poles;
    this.horses = horses;
    this.time = 0;

    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;
    let scale = params.size ? Number(params.size) : 1;
    carousel.scale.set(scale, scale, scale);
  }

  /**
   * @param {*} delta
   * @param {*} timeOfDay
   */
  stepWorld(delta, timeOfDay) {
    this.time += delta * 0.003;

    this.platform_group.rotateY(0.002 * delta);

    this.horses.forEach((horse) => {
      horse.group.position.y = 1.0 + 0.4 * Math.sin(this.time + horse.phase);
    });
  }
}

let birdObCtr = 0;

/**
 * @typedef BirdProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=5]
 * @property {number} [z=0]
 * @property {number} [size=1]
 * @property {number} [radius=4]
 */
export class GrBird extends GrObject {
  /**
   * @param {BirdProperties} params
   */
  constructor(params = {}) {
    let bird = new T.Group();

    let bodyMat = new T.MeshStandardMaterial({
      color: "purple",
      metalness: 0.2,
      roughness: 0.7,
    });
    let wingMat = new T.MeshStandardMaterial({
      color: "violet",
      metalness: 0.2,
      roughness: 0.7,
    });

    // body
    let body = new T.Mesh(new T.SphereGeometry(0.25, 16, 16), bodyMat);
    bird.add(body);

    // wings
    let leftWing = new T.Mesh(new T.BoxGeometry(0.5, 0.05, 0.2), wingMat);
    leftWing.position.set(-0.35, 0, 0);
    bird.add(leftWing);

    let rightWing = new T.Mesh(new T.BoxGeometry(0.5, 0.05, 0.2), wingMat);
    rightWing.position.set(0.35, 0, 0);
    bird.add(rightWing);

    // head
    let head = new T.Mesh(new T.SphereGeometry(0.14, 16, 16), bodyMat);
    head.position.set(0.28, 0.08, 0);
    bird.add(head);

    super(`Bird-${birdObCtr++}`, bird);

    this.whole_ob = bird;
    this.leftWing = leftWing;
    this.rightWing = rightWing;

    this.centerX = params.x ? Number(params.x) : 0;
    this.centerY = params.y ? Number(params.y) : 5;
    this.centerZ = params.z ? Number(params.z) : 0;
    this.radius = params.radius ? Number(params.radius) : 10;
    this.angle = 0;

    let scale = params.size ? Number(params.size) : 1;
    this.whole_ob.scale.set(scale, scale, scale);
  }

  /**
   * @param {*} delta
   * @param {*} timeOfDay
   */
  stepWorld(delta, timeOfDay) {
    this.angle += 0.002 * delta;

    // hover
    let x = this.centerX + this.radius * Math.cos(this.angle);
    let z = this.centerZ + this.radius * Math.sin(this.angle);
    let y = this.centerY + 0.3 * Math.sin(this.angle * 2);

    this.whole_ob.position.set(x, y, z);

    // face the flying direction
    this.whole_ob.rotation.y = -this.angle + Math.PI / 2;

    // wings flap
    let flap = Math.sin(this.angle * 8) * 0.6;
    this.leftWing.rotation.z = flap;
    this.rightWing.rotation.z = -flap;
  }
}

let teacupsObCtr = 0;

/**
 * @typedef TeacupsProperties
 * @type {object}
 * @property {number} [x=0]
 * @property {number} [y=0]
 * @property {number} [z=0]
 * @property {number} [size=1]
 */
export class GrTeacups extends GrObject {
  /**
   * @param {TeacupsProperties} params
   */
  constructor(params = {}) {
    let teacups = new T.Group();
    teacups.name = `Teacups-${teacupsObCtr++}`;
    super(teacups.name, teacups);

    let base = new T.Mesh(
      new T.CylinderGeometry(2.8, 3, 0.4, 32),
      new T.MeshStandardMaterial({
        color: "#6ec6ff",
        metalness: 0.2,
        roughness: 0.7,
      }),
    );
    base.position.y = 0.2;
    teacups.add(base);

    let platformGroup = new T.Group();
    platformGroup.position.y = 0.45;
    teacups.add(platformGroup);

    let platform = new T.Mesh(
      new T.CylinderGeometry(2.5, 2.5, 0.2, 32),
      new T.MeshStandardMaterial({
        color: "#ffd54f",
        metalness: 0.2,
        roughness: 0.7,
      }),
    );
    platformGroup.add(platform);

    let centerPole = new T.Mesh(
      new T.CylinderGeometry(0.15, 0.15, 1.2, 16),
      new T.MeshStandardMaterial({
        color: "#888888",
        metalness: 0.6,
        roughness: 0.4,
      }),
    );
    centerPole.position.y = 0.6;
    platformGroup.add(centerPole);

    this.cupGroups = [];
    const cupColors = [
      "#ff8a80",
      "#80d8ff",
      "#ccff90",
      "#ffd180",
      "#ea80fc",
      "#ffff8d",
    ];
    const numCups = 6;
    const radius = 1.7;

    for (let i = 0; i < numCups; i++) {
      let holder = new T.Group();
      let angle = (i / numCups) * Math.PI * 2;
      holder.position.set(
        radius * Math.cos(angle),
        0.15,
        radius * Math.sin(angle),
      );
      platformGroup.add(holder);

      let cupGroup = new T.Group();
      holder.add(cupGroup);

      let cupMat = new T.MeshStandardMaterial({
        color: cupColors[i % cupColors.length],
        metalness: 0.2,
        roughness: 0.7,
      });

      let cup = new T.Mesh(
        new T.CylinderGeometry(0.45, 0.35, 0.6, 20, 1, true),
        cupMat,
      );
      cup.position.y = 0.3;
      cupGroup.add(cup);

      let cupBottom = new T.Mesh(
        new T.CylinderGeometry(0.35, 0.35, 0.08, 20),
        cupMat,
      );
      cupBottom.position.y = 0.04;
      cupGroup.add(cupBottom);

      let handle = new T.Mesh(
        new T.TorusGeometry(0.14, 0.03, 10, 20, Math.PI),
        new T.MeshStandardMaterial({
          color: "#ffffff",
          metalness: 0.3,
          roughness: 0.5,
        }),
      );
      handle.rotation.z = Math.PI / 2;
      handle.position.set(0.42, 0.35, 0);
      cupGroup.add(handle);

      let seat = new T.Mesh(
        new T.CylinderGeometry(0.08, 0.08, 0.35, 12),
        new T.MeshStandardMaterial({
          color: "#795548",
          metalness: 0.1,
          roughness: 0.8,
        }),
      );
      seat.position.y = 0.2;
      cupGroup.add(seat);

      this.cupGroups.push({
        group: cupGroup,
        offset: i * 0.8,
      });
    }

    this.whole_ob = teacups;
    this.platformGroup = platformGroup;
    this.time = 0;

    this.whole_ob.position.x = params.x ? Number(params.x) : 0;
    this.whole_ob.position.y = params.y ? Number(params.y) : 0;
    this.whole_ob.position.z = params.z ? Number(params.z) : 0;

    let scale = params.size ? Number(params.size) : 1;
    this.whole_ob.scale.set(scale, scale, scale);
  }

  /**
   * @param {*} delta
   * @param {*} timeOfDay
   */
  stepWorld(delta, timeOfDay) {
    this.time += delta * 0.002;

    this.platformGroup.rotateY(0.0015 * delta);

    this.cupGroups.forEach((cup) => {
      cup.group.rotation.y += 0.003 * delta;
      cup.group.position.y = 0.02 * Math.sin(this.time * 3 + cup.offset);
    });
  }
}

let ferrisObCtr = 0;

export class GrFerrisWheel extends GrObject {
  constructor(params = {}) {
    let wheel = new T.Group();

    // base
    let base = new T.Mesh(
      new T.BoxGeometry(2, 0.3, 2),
      new T.MeshStandardMaterial({ color: "gray" }),
    );
    base.position.y = 0.15;
    wheel.add(base);

    // support
    let support = new T.Mesh(
      new T.BoxGeometry(0.2, 4, 0.2),
      new T.MeshStandardMaterial({ color: "red" }),
    );
    support.position.y = 2;
    wheel.add(support);

    // rotating wheel group
    let wheelGroup = new T.Group();
    wheelGroup.position.y = 3;
    wheel.add(wheelGroup);

    let radius = 2;

    // rim
    let rim = new T.Mesh(
      new T.TorusGeometry(radius, 0.1, 16, 40),
      new T.MeshStandardMaterial({ color: "yellow" }),
    );
    wheelGroup.add(rim);

    // gondolas
    let gondolas = [];
    let num = 8;

    for (let i = 0; i < num; i++) {
      let holder = new T.Group();
      wheelGroup.add(holder);

      let angle = (i / num) * Math.PI * 2;
      holder.position.set(
        radius * Math.cos(angle),
        radius * Math.sin(angle),
        0,
      );

      let cabin = new T.Mesh(
        new T.BoxGeometry(0.4, 0.4, 0.4),
        new T.MeshStandardMaterial({ color: "blue" }),
      );
      holder.add(cabin);

      gondolas.push(holder);
    }

    super(`Ferris-${ferrisObCtr++}`, wheel);

    this.whole_ob = wheel;
    this.wheelGroup = wheelGroup;
    this.gondolas = gondolas;
    this.angle = 0;

    this.whole_ob.position.set(params.x || 0, params.y || 0, params.z || 0);

    let scale = params.size || 1;
    wheel.scale.set(scale, scale, scale);
  }

  stepWorld(delta) {
    this.angle += 0.0015 * delta;
    this.wheelGroup.rotation.z = this.angle;

    this.gondolas.forEach((g) => {
      g.rotation.z = -this.angle;
    });
  }
}
