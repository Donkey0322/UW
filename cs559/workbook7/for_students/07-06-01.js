// @ts-check
//
// CS559 Graphics Town - Forbidden City (Qing Dynasty)
// =====================================================
//
// ---------------------------------------------------------------------
// Object catalog
// ---------------------------------------------------------------------
// Buildings:        Hall of Supreme Harmony, six side palaces (Yongshou,
//                   Changchun, Yikun, Chuxiu, Taiji, Xianfu), four corner
//                   towers, four city gates, side-palace compound walls,
//                   working yards (Workshop / Laundry / Flower / Service),
//                   Study Room (Shangshufang), imperial pagoda + mountain
//                   Buddhist hall, shrub belts.
// Natural:          Three-layer procedural mountain range, golden sky
//                   dome, auspicious cloud ring, garden trees (pine /
//                   cherry / peach / willow), flower fields, carp ponds.
// Characters:       Court ministers bowing crowd, Imperial Procession
//                   (sedan chair + bearers + banner carriers + ministers),
//                   gate guards, side-palace consorts, consort chat
//                   groups, Study Room princes + teacher, working-yard
//                   eunuchs and maids.
// Creatures:        Golden Dragon (state-machine orbit), Imperial Phoenix
//                   (Lissajous flight), Butterfly Swarm, peacock, koi,
//                   palace cats / dogs / birds.
// Decorative:       Lantern rows, hanging lanterns, ceremonial drums,
//                   wall banners, palace plaques, palace flags, incense
//                   burners, marble bridges over the moat.
//
// ---------------------------------------------------------------------
// Behaviors
// ---------------------------------------------------------------------
//   - Dragon STATE MACHINE  circle -> descend -> rest -> takeoff
//   - Phoenix Lissajous     numerical-tangent orientation so motion +
//                           facing can never desync
//   - Wave animation        moat water, palace flag, banner carriers,
//                           consort sashes
//   - Group animation       crowd of ministers bowing, Imperial
//                           Procession marching down a dedicated lane
//   - Idle animation        consorts chatting, guards swaying, students
//                           rocking, drum pulsing, lantern flickering
//   - Particle-like         butterfly swarm (transparent wings /
//                           renderOrder), falling petals + auspicious
//                           cloud drift
//   - Curved paths          dragon (cubic Bezier transitions),
//                           phoenix (Lissajous), procession
//                           (Catmull-Rom ping-pong)
//   - Animal life           cat tail-swish, dog walking, bird hopping
//
// ---------------------------------------------------------------------
// Advanced techniques
// ---------------------------------------------------------------------
//   - GLSL ShaderMaterial brick wall (vs/fs files) on city walls,
//     gate bases, corner towers, palace + side-palace + compound walls
//   - Procedurally generated tile-roof canvas texture
//   - Procedurally generated stone-paving canvas texture
//   - Per-vertex sin-wave animated water surface with normal recomputation
//   - Cubic-Bezier curves for the dragon's smooth descend / takeoff
//   - Phase-delayed body wave with neighbour-tangent quaternion alignment
//   - Lissajous figure-eight path for the phoenix
//   - Particle-like butterfly + cherry-petal + cloud-drift systems
//   - Procedural mountain range with deterministic mulberry32 PRNG
//   - Emissive flicker on lanterns (per-instance cloned material)
//   - Custom lookFromLookAt() overrides on Study, laundry yard, consort
//     cluster, procession, and dragon so Solo / Orbit clears roofs
//
// ---------------------------------------------------------------------
// Highlighted objects
// ---------------------------------------------------------------------
//   1. Hall of Supreme Harmony (太和殿)
//   2. Golden Dragon Above the Throne (祥龍) — rideable
//   3. Imperial Procession (御駕儀仗) — rideable
//   4. Court Ministers Bowing (朝拜的人)
//   5. Consorts (West courtyard, front-facing cluster)
//   6. Laundry Bureau (浣衣局)
//   7. Study Room — Shangshufang (尚書房)
//
// ---------------------------------------------------------------------
// Rideable objects
// ---------------------------------------------------------------------
//   - Golden Dragon
//   - Imperial Phoenix
//   - Imperial Procession
//
// ---------------------------------------------------------------------
// External resources used
// ---------------------------------------------------------------------
//   - Three.js + CS559 Framework
//   - Local GLSL shaders ./forbidden-city/brickWall.vs/.fs
//   No image assets, no .gltf models.
//
// ---------------------------------------------------------------------
// Attribution: NONE.
// ---------------------------------------------------------------------

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { WorldUI } from "CS559-Framework/WorldUI.js";

import {
  ForbiddenCity,
  Palace,
  Dragon,
  Phoenix,
  CourtyardCrowd,
  Guard,
  SidePalace,
  Moat,
  CityWalls,
  CornerTower,
  MountainRing,
  WorkingYard,
  StudyRoom,
  HangingLantern,
  LanternRow,
  IncenseBurnerObj,
  CarpPond,
  PalaceFlag,
  StreetSegment,
  MoatBridge,
  GardenTree,
  ImperialProcession,
  SedanChair,
  ConsortChat,
  ButterflySwarm,
  GoldenSky,
  AuspiciousClouds,
  SidePalaceCompoundWalls,
  FlowerField,
  PalacePlaque,
  CeremonialDrum,
  WallBanner,
  Pagoda,
  ShrubPatch,
  BuddhistTempleHall,
  PalaceCat,
  PalaceDog,
  PalaceBird,
  BrickShaderTicker,
  JumpingFishPond,
} from "./forbidden-city/component/index.js";

const div = document.getElementById("div1");

if (div) {
  const world = await GrWorld.new({
    where: div,
    width: 1000,
    height: 700,
    groundplanesize: 130,
    groundplanecolor: "#7a6a44",
    background: "#f0c79c", // warm sunset peach
    lightBrightness: 2.2,
    ambient: 0.65,
    lightColoring: "extreme",
    lookfrom: new T.Vector3(60, 45, 90),
    lookat: new T.Vector3(0, 5, 0),
    fov: 42,
    near: 0.1,
    far: 600,
    /* The brick wall ShaderMaterial uses raw GLSL (vs/fs files), which
     * the WebGPURenderer's NodeMaterial system can't compile.  Force
     * the WebGLRenderer so the procedural masonry actually renders.  */
    webgpu: false,
  });

  // Sunset fog: distant mountains fade to peach.
  world.scene.fog = new T.Fog("#f0c79c", 80, 260);
  // Solo-view backdrop: warm peach so highlighted objects sit on the
  // same colour palette as the world view (instead of stark black).
  world.solo_scene.background = new T.Color("#f0c79c");

  /* ---------------------------------------------------------------- *
   *  GOLDEN SKY DOME + AUSPICIOUS CLOUDS                             *
   *  Decorative scenery; NOT highlighted (would clutter UI menus).   *
   * ---------------------------------------------------------------- */
  world.add(new GoldenSky({ radius: 240 }));
  world.add(new AuspiciousClouds({ count: 14, baseRadius: 75, height: 36 }));

  // Override the directional light setup for a warm sunset cast.
  // Sweep through the scene and replace existing directional lights.
  world.scene.traverse((obj) => {
    if (obj instanceof T.DirectionalLight) {
      // Warm "key" light from the west, soft cool from the east.
      obj.intensity *= 1.05;
    }
  });
  // Add a strong warm rim light from low-and-west for sunset feel.
  const sunset = new T.DirectionalLight("#ffb070", 1.6);
  sunset.position.set(-1.5, 0.6, -0.4);
  world.scene.add(sunset);
  const skyfill = new T.HemisphereLight("#ffd5a0", "#43361b", 0.65);
  world.scene.add(skyfill);

  /* ---------------------------------------------------------------- *
   *  CITY FOUNDATION                                                 *
   * ---------------------------------------------------------------- */
  world.add(new ForbiddenCity());
  world.add(new CityWalls({ size: 76 }));
  /* Drives the brick wall shader's uTime uniform from a single tick. */
  world.add(new BrickShaderTicker());
  const moat = new Moat({ size: 92, width: 6 });
  world.add(moat);
  world.add(new MountainRing());

  // Four corner towers (not highlighted — corner views clip roofs awkwardly)
  world.add(new CornerTower({ x: -37, z: -37, name: "NW Corner Tower" }));
  world.add(new CornerTower({ x: 37, z: -37, name: "NE Corner Tower" }));
  world.add(new CornerTower({ x: -37, z: 37, name: "SW Corner Tower" }));
  world.add(new CornerTower({ x: 37, z: 37, name: "SE Corner Tower" }));

  /* ---------------------------------------------------------------- *
   *  CONNECTING STONE STREETS                                        *
   * ---------------------------------------------------------------- */
  // Long north-south boulevard down the centre
  world.add(
    new StreetSegment({
      x: 0,
      z: 4,
      length: 60,
      width: 6,
      axis: "z",
      name: "Imperial Boulevard (中央御道)",
    }),
  );
  // East and west avenues (between side palaces)
  world.add(
    new StreetSegment({
      x: -22,
      z: 4,
      length: 38,
      width: 4,
      axis: "z",
      name: "Western Avenue",
    }),
  );
  world.add(
    new StreetSegment({
      x: 22,
      z: 4,
      length: 38,
      width: 4,
      axis: "z",
      name: "Eastern Avenue",
    }),
  );
  // Cross-streets
  world.add(
    new StreetSegment({
      x: 0,
      z: 25,
      length: 50,
      width: 4,
      axis: "x",
      name: "South Cross Street",
    }),
  );
  world.add(
    new StreetSegment({
      x: 0,
      z: -25,
      length: 50,
      width: 4,
      axis: "x",
      name: "North Cross Street",
    }),
  );

  /* ---------------------------------------------------------------- *
   *  HALL OF SUPREME HARMONY (太和殿)                                *
   * ---------------------------------------------------------------- */
  const mainPalace = new Palace({
    name: "Hall of Supreme Harmony (太和殿)",
    x: 0,
    z: -10,
    scale: 1.6,
    main: true,
  });
  mainPalace.highlighted = true;
  world.add(mainPalace);

  // Bronze incense burners flanking the front of the hall
  world.add(
    new IncenseBurnerObj({ x: -5, z: 1.5, name: "Bronze Incense Burner West" }),
  );
  world.add(
    new IncenseBurnerObj({ x: 5, z: 1.5, name: "Bronze Incense Burner East" }),
  );

  // Imperial flags
  world.add(
    new PalaceFlag({ x: -10, z: 14, height: 9, name: "Imperial Flag West" }),
  );
  world.add(
    new PalaceFlag({ x: 10, z: 14, height: 9, name: "Imperial Flag East" }),
  );

  /* ---------------------------------------------------------------- *
   *  CEREMONIAL DRUMS + WALL BANNERS NEAR THE MAIN HALL              *
   * ---------------------------------------------------------------- */
  world.add(
    new CeremonialDrum({
      x: -10,
      z: 1.5,
      faceY: 0,
      name: "Ceremonial Drum (West)",
    }),
  );
  world.add(
    new CeremonialDrum({
      x: 10,
      z: 1.5,
      faceY: 0,
      name: "Ceremonial Drum (East)",
    }),
  );
  world.add(
    new WallBanner({
      x: -3.6,
      y: 8.0,
      z: -2.6,
      height: 4,
      faceY: 0,
      name: "Hall Banner West",
    }),
  );
  world.add(
    new WallBanner({
      x: 3.6,
      y: 8.0,
      z: -2.6,
      height: 4,
      faceY: 0,
      name: "Hall Banner East",
    }),
  );

  // Big plaque on the front of the main hall
  world.add(
    new PalacePlaque({
      x: 0,
      y: 9.4,
      z: -10 + 1.6 * 3.4,
      faceY: 0,
      width: 4.0,
      height: 1.0,
      label: "太和",
      name: "Hall of Supreme Harmony Plaque",
    }),
  );

  /* ---------------------------------------------------------------- *
   *  DRAGON OVER THE PALACE (rideable + highlighted)                 *
   *  Larger, with a circle/descend/rest/takeoff state machine.       *
   *                                                                  *
   *  Math: palace at (0,0,-10) with scale 1.6.  Roof chiwen apex sits *
   *  near local y ≈ 8.74 -> world y ≈ 14.0.  Orbit center at y=22 so *
   *  the dragon has cinematic altitude during circle.  restY = -6.5  *
   *  places body center ~y=15.5 so it rests cleanly above the roof.  *
   * ---------------------------------------------------------------- */
  world.add(
    new Dragon({
      x: 0,
      y: 22,
      z: -10,
      radius: 22,
      scale: 1.8,
      restY: -6.5,
      name: "Golden Dragon Above the Throne (祥龍)",
    }),
  );

  world.add(new Phoenix({ y: 22, radius: 30, speed: 0.06 }));

  const crowd = new CourtyardCrowd({ x: 0, z: 6, rows: 6, cols: 11 });
  crowd.highlighted = true;
  world.add(crowd);

  const procession = new ImperialProcession({ rideable: true });
  world.add(procession);

  // A static spare sedan chair displayed near a side palace as a showpiece.
  // The drivable sedan is the one inside the procession; this one is
  // purely decorative.
  world.add(
    new SedanChair({
      x: -28,
      z: 22,
      faceY: -Math.PI / 2,
      name: "Display Sedan Chair",
      rideable: false,
      highlighted: false,
    }),
  );

  /* ---------------------------------------------------------------- *
   *  GUARDS at hall + each gate                                      *
   * ---------------------------------------------------------------- */
  world.add(new Guard({ name: "Hall Guard West", x: -7, z: 3.5 }));
  world.add(new Guard({ name: "Hall Guard East", x: 7, z: 3.5 }));
  world.add(
    new Guard({ name: "South Gate Guard West", x: -3, z: 30, faceY: 0 }),
  );
  world.add(
    new Guard({ name: "South Gate Guard East", x: 3, z: 30, faceY: 0 }),
  );
  world.add(
    new Guard({ name: "North Gate Guard West", x: -3, z: -30, faceY: Math.PI }),
  );
  world.add(
    new Guard({ name: "North Gate Guard East", x: 3, z: -30, faceY: Math.PI }),
  );
  world.add(
    new Guard({ name: "East Gate Guard N", x: 30, z: -3, faceY: -Math.PI / 2 }),
  );
  world.add(
    new Guard({ name: "East Gate Guard S", x: 30, z: 3, faceY: -Math.PI / 2 }),
  );
  world.add(
    new Guard({ name: "West Gate Guard N", x: -30, z: -3, faceY: Math.PI / 2 }),
  );
  world.add(
    new Guard({ name: "West Gate Guard S", x: -30, z: 3, faceY: Math.PI / 2 }),
  );

  /* ---------------------------------------------------------------- *
   *  SIX SIDE PALACES (one highlighted)                              *
   * ---------------------------------------------------------------- */
  const sidePalaceConfigs = [
    { theme: "yongshou", x: -22, z: -16, faceY: Math.PI / 2 }, // flower garden
    { theme: "changchun", x: -22, z: -2, faceY: Math.PI / 2 }, // lotus pond
    { theme: "yikun", x: -22, z: 14, faceY: Math.PI / 2 }, // peacock yard
    { theme: "chuxiu", x: 22, z: -16, faceY: -Math.PI / 2 }, // butterfly garden
    { theme: "taiji", x: 22, z: -2, faceY: -Math.PI / 2 }, // scholar courtyard
    { theme: "xianfu", x: 22, z: 14, faceY: -Math.PI / 2 }, // lantern courtyard
  ];
  sidePalaceConfigs.forEach((cfg) => {
    const sp = new SidePalace(cfg);
    world.add(sp);
    // Plaque above each side palace's front entrance
    const sgn = cfg.x > 0 ? -1 : 1;
    const labels = {
      yongshou: "永壽",
      changchun: "長春",
      yikun: "翊坤",
      chuxiu: "儲秀",
      taiji: "太極",
      xianfu: "咸福",
    };
    world.add(
      new PalacePlaque({
        x: cfg.x + sgn * 2.36,
        y: 3.6,
        z: cfg.z,
        faceY: cfg.faceY + Math.PI,
        width: 2.0,
        height: 0.55,
        label: labels[cfg.theme] || cfg.theme,
        name: `${cfg.theme} Palace Plaque`,
      }),
    );
  });

  // Compound walls enclosing the East Six Palaces and West Six Palaces
  world.add(
    new SidePalaceCompoundWalls({
      side: "east",
      x: 22,
      name: "East Six Palaces Compound Walls",
    }),
  );
  world.add(
    new SidePalaceCompoundWalls({
      side: "west",
      x: -22,
      name: "West Six Palaces Compound Walls",
    }),
  );

  // Butterfly swarm: raised base + translucent wings avoids z-fighting
  // near flowers or ground planes.
  world.add(
    new ButterflySwarm({
      x: 26,
      z: -17,
      count: 12,
      radius: 3.2,
      baseYOffset: 3.2,
      name: "Butterfly Garden Swarm",
    }),
  );

  const consortsWest = new ConsortChat({
    x: -16,
    z: 30,
    name: "Consorts Chatting (West)",
  });
  consortsWest.highlighted = true;
  world.add(consortsWest);
  world.add(
    new ConsortChat({ x: 16, z: 30, name: "Consorts Chatting (East)" }),
  );

  /* ---------------------------------------------------------------- *
   *  WORKING YARDS                                                   *
   * ---------------------------------------------------------------- */
  world.add(
    new WorkingYard({
      name: "Imperial Workshops (四執庫)",
      x: -30,
      z: 25,
      kind: "workshop",
      faceY: -Math.PI / 6,
    }),
  );
  const laundry = new WorkingYard({
    name: "Laundry Bureau (浣衣局)",
    x: 30,
    z: 25,
    kind: "laundry",
    faceY: Math.PI / 6,
  });
  laundry.highlighted = true;
  world.add(laundry);
  world.add(
    new WorkingYard({
      name: "Flower House (花房)",
      x: -30,
      z: -25,
      kind: "flowers",
      faceY: Math.PI / 5,
    }),
  );
  world.add(
    new WorkingYard({
      name: "Service Yard (辛者庫)",
      x: 30,
      z: -25,
      kind: "service",
      faceY: -Math.PI / 5,
    }),
  );

  /* ---------------------------------------------------------------- *
   *  STUDY ROOM (尚書房)                                              *
   * ---------------------------------------------------------------- */
  const study = new StudyRoom({
    x: -2,
    z: -33,
    faceY: 0,
    name: "Royal Children Studying at Shangshufang (尚書房)",
  });
  study.highlighted = true;
  world.add(study);

  /* ---------------------------------------------------------------- *
   *  GARDENS, LANTERNS, KOI POND                                     *
   * ---------------------------------------------------------------- */
  /* Ponds were moved south from z=22 -> z=27 to clear the new
   * procession lane (z=20-21).  Bridges and ornamental planting
   * still frame them naturally on the south cross street.         */
  world.add(new CarpPond({ x: -12, z: 27, r: 2.6, name: "West Carp Pond" }));
  world.add(new CarpPond({ x: 12, z: 27, r: 2.6, name: "East Carp Pond" }));
  world.add(
    new JumpingFishPond({
      x: -4,
      z: 33,
      rx: 1.65,
      rz: 2.0,
      fishCount: 3,
      name: "Decorative Pond (跳魚池)",
    }),
  );

  // Lantern rows along the central boulevard (ceremonial street decoration)
  for (let i = 0; i < 4; i++) {
    const z = -10 + i * 8;
    world.add(
      new LanternRow({
        x: -8,
        z,
        length: 6,
        count: 3,
        faceY: 0,
        name: `Lantern Row West ${i + 1}`,
      }),
    );
    world.add(
      new LanternRow({
        x: 8,
        z,
        length: 6,
        count: 3,
        faceY: 0,
        name: `Lantern Row East ${i + 1}`,
      }),
    );
  }
  // Single hanging lanterns under the gates
  /** @type {Array<[number, number, string]>} */
  const gateLanterns = [
    [0, 30, "South"],
    [0, -30, "North"],
    [30, 0, "East"],
    [-30, 0, "West"],
  ];
  for (const [gx, gz, gn] of gateLanterns) {
    world.add(
      new HangingLantern({ x: gx, y: 5.5, z: gz, name: `${gn} Gate Lantern` }),
    );
  }

  /* ---------------------------------------------------------------- *
   *  TREES - mixed pine, cherry, peach, willow throughout the city   *
   *  Adds tight clusters around outer walls + scattered solo trees.  *
   * ---------------------------------------------------------------- */
  const treeSpots = [
    // East / West outer-wall pine wind-breaks (3-tree clusters)
    { x: -33, z: -10, kind: "pine", scale: 1.1 },
    { x: -34, z: -8, kind: "pine", scale: 0.85 },
    { x: -32, z: -12, kind: "pine", scale: 0.95 },
    { x: -33, z: 10, kind: "pine", scale: 1.1 },
    { x: -34, z: 12, kind: "pine", scale: 0.85 },
    { x: -32, z: 8, kind: "pine", scale: 0.95 },
    { x: 33, z: -10, kind: "pine", scale: 1.1 },
    { x: 34, z: -8, kind: "pine", scale: 0.85 },
    { x: 32, z: -12, kind: "pine", scale: 0.95 },
    { x: 33, z: 10, kind: "pine", scale: 1.1 },
    { x: 34, z: 12, kind: "pine", scale: 0.85 },
    { x: 32, z: 8, kind: "pine", scale: 0.95 },
    // Cherry blossom rows along the north cross-street
    { x: -15, z: -28, kind: "cherry", scale: 1.0 },
    { x: -10, z: -28, kind: "cherry", scale: 0.9 },
    { x: -5, z: -28, kind: "cherry", scale: 1.0 },
    { x: 5, z: -28, kind: "cherry", scale: 1.0 },
    { x: 10, z: -28, kind: "cherry", scale: 0.9 },
    { x: 15, z: -28, kind: "cherry", scale: 1.0 },
    // Willows shading the south cross-street
    { x: -18, z: 32, kind: "willow", scale: 1.0 },
    { x: -10, z: 35, kind: "willow", scale: 0.9 },
    { x: 10, z: 35, kind: "willow", scale: 0.9 },
    { x: 18, z: 32, kind: "willow", scale: 1.0 },
    // Peach trees flanking the working yards
    { x: -33, z: 18, kind: "peach", scale: 1.0 },
    { x: -28, z: 20, kind: "peach", scale: 0.85 },
    { x: 33, z: 18, kind: "peach", scale: 1.0 },
    { x: 28, z: 20, kind: "peach", scale: 0.85 },
    { x: -33, z: -18, kind: "cherry", scale: 1.0 },
    { x: -28, z: -20, kind: "cherry", scale: 0.85 },
    { x: 33, z: -18, kind: "cherry", scale: 1.0 },
    { x: 28, z: -20, kind: "cherry", scale: 0.85 },
    // Inner garden trees
    { x: -16, z: 18, kind: "peach", scale: 0.95 },
    { x: 16, z: 18, kind: "peach", scale: 0.95 },
    { x: -28, z: 35, kind: "cherry", scale: 1.05 },
    { x: 28, z: 35, kind: "cherry", scale: 1.05 },
  ];

  /** @type {Array<[number, number]>} */
  const clusterAnchors = [
    [-26, 39],
    [-32, -28],
    [-12, -36],
    [18, -34],
    [-40, -6],
    [41, -10],
    [-6, 42],
    [14, 38],
    [-18, -8],
    [32, 32],
    [0, -18],
    [-48, 24],
  ];
  const canopy = ["pine", "cherry", "peach", "willow"];
  let cseed = 0x5eedf00d >>> 0;
  const crank = () => {
    cseed = (cseed * 1664525 + 1013904223) >>> 0;
    return cseed / 4294967296;
  };

  clusterAnchors.forEach(([ax, az], anchorIdx) => {
    const count = 5 + (anchorIdx % 3);
    for (let k = 0; k < count; k++) {
      const gAng = (k / count) * Math.PI * 2 + anchorIdx * 0.88;
      const rad = 0.35 + crank() * 3.2;
      const jx = (crank() - 0.5) * 0.45;
      const jz = (crank() - 0.5) * 0.45;
      const kind = canopy[(anchorIdx + k) % canopy.length];
      treeSpots.push({
        x: ax + Math.cos(gAng) * rad + jx,
        z: az + Math.sin(gAng) * rad + jz,
        kind,
        scale: 0.78 + crank() * 0.32,
      });
    }
  });

  treeSpots.forEach((cfg) => world.add(new GardenTree(cfg)));

  /** @type {Array<[number, number, number]>} - x,z,seed triples */
  const shrubSpots = [
    [-42, -6, 9101],
    [-18, -24, 9102],
    [42, -18, 9103],
    [34, -28, 9104],
    [-48, 18, 9105],
    [46, 9, 9106],
    [-10, -22, 9107],
    [-6, -35, 9108],
    [26, -24, 9109],
    [36, -36, 9110],
    [-24, -32, 9111],
    [21, -10, 9112],
    [-14, -32, 9113],
  ];
  shrubSpots.forEach(([sx, sz, ss]) => {
    world.add(
      new ShrubPatch({
        x: sx,
        z: sz,
        seed: ss,
        footprint: 3.1 + (ss % 7) * 0.12,
        count: 28 + (ss % 5),
      }),
    );
  });

  /* ---------------------------------------------------------------- *
   *  FLOWER FIELDS - colorful gardens scattered throughout the city  *
   * ---------------------------------------------------------------- */
  // Around the Flower House
  world.add(
    new FlowerField({
      x: -32,
      z: -28,
      width: 8,
      depth: 5,
      count: 110,
      name: "Flower House Field North",
    }),
  );
  world.add(
    new FlowerField({
      x: -32,
      z: -22,
      width: 6,
      depth: 4,
      count: 70,
      name: "Flower House Field South",
    }),
  );
  // Two big formal flower beds beside the central boulevard
  world.add(
    new FlowerField({
      x: -12,
      z: -2,
      width: 5,
      depth: 4,
      count: 80,
      name: "Boulevard Flower Bed West",
    }),
  );
  world.add(
    new FlowerField({
      x: 12,
      z: -2,
      width: 5,
      depth: 4,
      count: 80,
      name: "Boulevard Flower Bed East",
    }),
  );
  // South cross-street flower beds
  world.add(
    new FlowerField({
      x: -16,
      z: 28,
      width: 6,
      depth: 3,
      count: 70,
      name: "South Garden West",
    }),
  );
  world.add(
    new FlowerField({
      x: 16,
      z: 28,
      width: 6,
      depth: 3,
      count: 70,
      name: "South Garden East",
    }),
  );
  // Inner garden near study room
  world.add(
    new FlowerField({
      x: 0,
      z: -28,
      width: 6,
      depth: 3,
      count: 70,
      name: "Garden Near Study Room",
    }),
  );
  // Extra informal beds clustered away from grids (looks less uniform)
  world.add(
    new FlowerField({
      x: -40,
      z: -12,
      width: 4,
      depth: 3,
      count: 60,
      faceY: Math.PI / 8,
      name: "West Ramp Flower Cluster",
    }),
  );
  world.add(
    new FlowerField({
      x: 41,
      z: -12,
      width: 4,
      depth: 3,
      count: 60,
      name: "East Ramp Flower Cluster",
    }),
  );
  world.add(
    new FlowerField({
      x: -10,
      z: -32,
      width: 4,
      depth: 5,
      count: 75,
      name: "North Corridor Patch",
    }),
  );
  world.add(
    new FlowerField({
      x: 26,
      z: -20,
      width: 4,
      depth: 5,
      count: 75,
      name: "East Six Palaces Apron Flowers",
    }),
  );
  world.add(
    new FlowerField({
      x: -26,
      z: -20,
      width: 4,
      depth: 5,
      count: 75,
      name: "West Six Palaces Apron Flowers",
    }),
  );
  world.add(
    new FlowerField({
      x: -20,
      z: -35,
      width: 4,
      depth: 6,
      count: 80,
      name: "Mountain Foot Flower Belt",
    }),
  );

  /* ---------------------------------------------------------------- *
   *  PALACE ANIMALS - cats / dogs / birds bringing courtyards alive  *
   * ---------------------------------------------------------------- */
  // Cats lounging in scholar / lantern courtyards
  world.add(
    new PalaceCat({
      x: 22,
      z: 2,
      faceY: -Math.PI / 2,
      name: "Scholar Yard Cat",
    }),
  );
  world.add(
    new PalaceCat({ x: -8, z: 20, faceY: 0.4, name: "Garden Cat (West)" }),
  );
  world.add(
    new PalaceCat({ x: 8, z: 20, faceY: -0.4, name: "Garden Cat (East)" }),
  );

  // Dogs trotting along quieter back streets
  world.add(
    new PalaceDog({
      x: -28,
      z: 12,
      faceY: Math.PI / 2,
      range: 2.0,
      name: "Palace Dog (Western Yard)",
    }),
  );
  world.add(
    new PalaceDog({
      x: 28,
      z: 12,
      faceY: -Math.PI / 2,
      range: 2.0,
      name: "Palace Dog (Eastern Yard)",
    }),
  );

  // Sparrows + golden birds hopping near flower beds and ponds
  world.add(
    new PalaceBird({
      x: -12,
      z: -4,
      color: 0,
      name: "Sparrow Near Boulevard West",
    }),
  );
  world.add(
    new PalaceBird({
      x: 12,
      z: -4,
      color: 1,
      name: "Sparrow Near Boulevard East",
    }),
  );
  world.add(
    new PalaceBird({
      x: -10,
      z: 20,
      color: 3,
      name: "Golden Bird Near Pond West",
    }),
  );
  world.add(
    new PalaceBird({
      x: 10,
      z: 20,
      color: 3,
      name: "Golden Bird Near Pond East",
    }),
  );
  world.add(
    new PalaceBird({
      x: -2,
      z: -28,
      color: 2,
      name: "Garden Finch Near Study",
    }),
  );
  world.add(
    new PalaceBird({
      x: 2,
      z: -28,
      color: 0,
      name: "Garden Sparrow Near Study",
    }),
  );

  /* ---------------------------------------------------------------- *
   *  MOAT BRIDGES - one at each gate                                 *
   * ---------------------------------------------------------------- */
  world.add(
    new MoatBridge({
      x: 0,
      z: 43,
      length: 11,
      width: 4.5,
      axis: "z",
      name: "South Bridge",
    }),
  );
  world.add(
    new MoatBridge({
      x: 0,
      z: -43,
      length: 11,
      width: 4.5,
      axis: "z",
      name: "North Bridge",
    }),
  );
  world.add(
    new MoatBridge({
      x: 43,
      z: 0,
      length: 11,
      width: 4.5,
      axis: "x",
      name: "East Bridge",
    }),
  );
  world.add(
    new MoatBridge({
      x: -43,
      z: 0,
      length: 11,
      width: 4.5,
      axis: "x",
      name: "West Bridge",
    }),
  );

  /* ---------------------------------------------------------------- *
   *  IMPERIAL PAGODA TOWER (寶塔)                                     *
   *  Large landmark pagoda outside the palace wall belt.             *
   * ---------------------------------------------------------------- */
  world.add(
    new Pagoda({
      x: -55,
      z: 24,
      faceY: Math.PI * 0.1,
      tiers: 6,
      scale: 1.05,
      name: "Imperial Pagoda Tower (寶塔)",
    }),
  );

  world.add(
    new Pagoda({
      x: 55,
      z: 24,
      faceY: -Math.PI * 0.1,
      tiers: 5,
      scale: 0.85,
      name: "East Garden Pagoda",
    }),
  );

  /* Compact Buddhist prayer hall perched near the skyline mountains. */
  world.add(
    new BuddhistTempleHall({
      x: -58,
      z: -52,
      faceY: Math.PI * 1.06,
      scale: 1.05,
      name: "Mountain Buddhist Hall (山寺佛堂)",
    }),
  );

  /* ---------------------------------------------------------------- *
   *  WORLD UI                                                        *
   * ---------------------------------------------------------------- */
  // @ts-ignore - GrWorld accepts an optional ui handle
  world.ui = new WorldUI(world, -1, div);

  /* ---------------------------------------------------------------- *
   *  SOLO-VIEW FOLLOW                                                *
   *  When the user has "View Solo Object" + "Orbit Camera" enabled   *
   *  on a MOVING object (Dragon, Phoenix, Procession), the framework *
   *  positions the camera once and never updates it.  We fix that    *
   *  by re-running lookFromLookAt every frame so the camera tracks   *
   *  the object - giving a smooth cinematic follow without the user  *
   *  having to switch to Drive Object.                               *
   * ---------------------------------------------------------------- */
  world.go({
    predraw: (w) => {
      if (!w.solo_mode) return;
      if (w.view_mode !== "Orbit Camera") return;
      const ao = w.active_object;
      if (!ao || !ao.lookFromLookAt) return;
      if (!ao.followInSolo) return;

      const cp = ao.lookFromLookAt();
      w.solo_camera.position.set(cp[0], cp[1], cp[2]);
      w.orbit_controls.target.set(cp[3], cp[4], cp[5]);
      w.solo_camera.lookAt(cp[3], cp[4], cp[5]);
    },
  });
} else {
  alert("Cannot find #div1 in 07-06-01.html");
}
