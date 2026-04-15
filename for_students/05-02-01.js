// @ts-check

// get things we need
import { GrWorld } from "CS559-Framework/GrWorld.js";
import {
  GrSimpleSwing,
  GrAdvancedSwing,
  GrColoredRoundabout,
  GrSimpleRoundabout,
  GrCarousel,
  GrBird,
  GrTeacups,
  GrFerrisWheel,
} from "./05-02-01-parkobjects.js";

let parkDiv = document.getElementById("div1");
let world = new GrWorld({
  groundplanesize: 20,
  where: parkDiv,
  renderparams: { preserveDrawingBuffer: true },
  id: "canvas",
});

let roundabout = new GrSimpleRoundabout({ x: -10 });
let roundabout_2 = new GrColoredRoundabout({ x: -2 });
let swing_1 = new GrSimpleSwing({ x: 6 });
let swing_2 = new GrAdvancedSwing({ x: 14 });
let carousel = new GrCarousel({ x: 14, z: 10 });
let bird = new GrBird({ x: 0, y: 6 });
let teacups = new GrTeacups({ x: 2, z: 10 });
let ferrisWheel = new GrFerrisWheel({ x: -10, z: 10 });

world.add(roundabout);
world.add(roundabout_2);
world.add(swing_1);
world.add(swing_2);
world.add(carousel);
world.add(bird);
world.add(teacups);
world.add(ferrisWheel);

world.go();

// 2026 Workbook
