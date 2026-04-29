// @ts-check

import * as T from "three";

// get things we need
import { GrWorld }  from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";
import * as AutoUI  from "CS559-Framework/AutoUI.js";
import * as SimpleObjects from "CS559-Framework/SimpleObjects.js"
import { EXRLoader } from 'three/addons/loaders/EXRLoader.js';

// Things we need for TSL
import { MeshBasicNodeMaterial, MeshStandardNodeMaterial } from 'three/webgpu';
import * as tsl from 'three/tsl';

// make a world
let world = await GrWorld.new({
  lights: [],
  groundplane: false,
});

// load in the environment map
// probably a bad idea to wait for it, but it's easy
// and we need to say that it is an environment
const envLoader = new EXRLoader();
const env = await envLoader.loadAsync("/textures/envmaps/indoorenvironment13.exr")
env.mapping = T.EquirectangularReflectionMapping;

// =====================================================
// Material Graph from TSL Graph Editor
// =====================================================

const _node0 = tsl.uv(0);
const _node1 = tsl.mul(_node0, 10);
const _node2 = tsl.mx_fractal_noise_float(_node1, 3, 2, 1.6, 0.6);
const _node3 = tsl.pow(_node2, 3);
const _node4 = tsl.add(_node3, 0.3);
const _node5 = tsl.add(_node3, 0.1);
const _node6 = tsl.add(_node3, 0.66);
const _node7 = tsl.vec3(_node4, _node5, _node6);

// Standard material, affected by lighting / environment
const material = new MeshStandardNodeMaterial({
  side: T.DoubleSide,
});
material.colorNode = _node7;

// Basic material, brighter and flatter
const material2 = new MeshBasicNodeMaterial({
  side: T.DoubleSide,
});
material2.colorNode = _node7;

// objects with those shaders
world.add(new SimpleObjects.GrSphere({ x: 2, y: 1, material: material }));

world.add(
  new SimpleObjects.GrSquareSign({
    x: 6,
    y: 1,
    size: 1,
    material: material,
  })
);

world.add(new SimpleObjects.GrSphere({ x: -6, y: 1, material: material2 }));

world.add(
  new SimpleObjects.GrSquareSign({
    x: -2,
    y: 1,
    size: 1,
    material: material2,
  })
);

// attach the environment to the world
world.scene.environment = env;
world.scene.background = env;

world.go();