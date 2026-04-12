// @ts-check

import * as T from "three";

// get things we need
import { GrWorld }  from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";
import * as AutoUI  from "CS559-Framework/AutoUI.js";
import * as SimpleObjects from "CS559-Framework/SimpleObjects.js"
import * as InputHelpers from "CS559/inputHelpers.js";
import { EXRLoader } from 'three/addons/loaders/EXRLoader.js';
import { RGBELoader } from "three/examples/jsm/loaders/RGBELoader.js";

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

// student should make more interesting objects
// student should apply some textures
world.add(new SimpleObjects.GrSphere({size:5, color:"white"}));


// OK, a second example - load the textures (again, the simple way)
// put a sphere with a simple texture
const texLoader = new T.TextureLoader();
const colors = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/baseColor.jpg");
const normals = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/normal.jpg");
const roughness = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/roughness.jpg");
const metalness = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/metalness.jpg");

world.add(new SimpleObjects.GrSphere({
    size:5, x:8,
    material : new T.MeshPhysicalMaterial(
        {
            map: colors,
            normalMap: normals,
            roughness: .3,
            metalness: .7
            //metalnessMap: metalness,
            //roughnessMap: roughness
        }
    )
}));

// attach the environment to the world
world.scene.environment = env;
world.scene.background = env;
world.go();

