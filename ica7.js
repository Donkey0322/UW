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
    lights : [],
    groundplane : false
});


// load in the environment map
// probably a bad idea to wait for it, but it's easy
// and we need to say that it is an environment
const envLoader = new EXRLoader();
const env = await envLoader.loadAsync("/textures/envmaps/indoorenvironment13.exr")
env.mapping = T.EquirectangularReflectionMapping;

// make a material with a shader

/////////////////////////////////////////////
// Material Graph
// when I write it by hand I use tsl as a module
// the graph editor tends to import individual symbols
const _node3 = tsl.color("purple");

// here is a fancier use of noise:
// tsl.mx_noise_vec3(tsl.uv(0).mul(9.9),1,0);

// Material
const material = new MeshStandardNodeMaterial({side:T.DoubleSide});
material.colorNode = _node3;

/* Same material, just more compactly... */
const material2 = new MeshBasicNodeMaterial({side:T.DoubleSide});
material2.colorNode = _node3;

// objects with those shaders
world.add(new SimpleObjects.GrSphere({ x: 2, y: 1, material: material }));
world.add(
    new SimpleObjects.GrSquareSign({ x: 6, y: 1, size: 1, material: material })
);

world.add(new SimpleObjects.GrSphere({ x: -6, y: 1, material: material2 }));
world.add(
    new SimpleObjects.GrSquareSign({ x: -2, y: 1, size: 1, material: material2 })
);


// attach the environment to the world
world.scene.environment = env;
world.scene.background = env;
world.go();

