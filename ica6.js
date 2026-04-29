// @ts-check

import * as T from "three";

// get things we need
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { EXRLoader } from "three/addons/loaders/EXRLoader.js";

// make a world
let world = await GrWorld.new({
  lights: [],
  groundplane: false,
});

// load in the environment map
const envLoader = new EXRLoader();
const env = await envLoader.loadAsync("/textures/envmaps/indoorenvironment13.exr");
env.mapping = T.EquirectangularReflectionMapping;

// attach the environment to the world
world.scene.environment = env;
world.scene.background = env;

// load texture maps
const texLoader = new T.TextureLoader();
const colors = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/baseColor.jpg");
const normals = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/normal.jpg");
const roughnessMap = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/roughness.jpg");
const metalnessMap = await texLoader.loadAsync("/models/ambientcg/MetalPlates001/metalness.jpg");

colors.colorSpace = T.SRGBColorSpace;

const sculpture = new T.Group();

const torusMat = new T.MeshPhysicalMaterial({
  map: colors,
  normalMap: normals,
  roughnessMap: roughnessMap,
  metalnessMap: metalnessMap,
  roughness: 0.25,
  metalness: 0.95,
  clearcoat: 0.4,
  clearcoatRoughness: 0.15,
  envMapIntensity: 1.5,
});

const torus = new T.Mesh(
  new T.TorusGeometry(3.2, 0.7, 32, 100),
  torusMat
);
torus.rotation.x = Math.PI / 5;
sculpture.add(torus);

const glassMat = new T.MeshPhysicalMaterial({
  color: "#cfe8ff",
  transmission: 1.0,
  transparent: true,
  opacity: 1.0,
  roughness: 0.03,
  metalness: 0.0,
  ior: 1.45,
  thickness: 1.2,
  specularIntensity: 1.0,
  envMapIntensity: 1.2,
});

const glassSphere = new T.Mesh(
  new T.SphereGeometry(1.6, 64, 64),
  glassMat
);
glassSphere.position.set(0, 0, 0);
sculpture.add(glassSphere);

const baseMat = new T.MeshPhysicalMaterial({
  color: "#888888",
  roughness: 0.2,
  metalness: 0.9,
  envMapIntensity: 1.3,
});

const base = new T.Mesh(
  new T.CylinderGeometry(2.2, 2.6, 0.8, 48),
  baseMat
);
base.position.set(0, -4.2, 0);
sculpture.add(base);

const topSphere = new T.Mesh(
  new T.SphereGeometry(0.55, 32, 32),
  new T.MeshPhysicalMaterial({
    color: "#dddddd",
    roughness: 0.08,
    metalness: 1.0,
    envMapIntensity: 1.8,
  })
);
topSphere.position.set(0, 3.8, 0);
sculpture.add(topSphere);

world.scene.add(sculpture);

world.go();