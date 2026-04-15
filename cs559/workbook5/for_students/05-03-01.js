// @ts-check

// get things we need
import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { AutoUI } from "CS559-Framework/AutoUI.js";
import {
  GrCrane,
  GrExcavator,
  GrDumpTruck,
  GrForkLift,
  GrTruckCrane,
} from "./05-03-01-constructionobjects.js";

let cDiv = document.getElementById("construction");
let world = new GrWorld({
  groundplanesize: 10,
  where: cDiv,
  renderparams: { preserveDrawingBuffer: true },
  id: "canvas",
});

let crane = new GrCrane({ x: 0, z: 0 });
world.add(crane);
let c_ui = new AutoUI(crane, {
  world,
  width: 300,
  where: cDiv,
  widthdiv: 1,
  adjusted: true,
});
c_ui.set("x", 0);
c_ui.set("z", 0);
c_ui.set("theta", 36);
c_ui.set("wire", 2);
c_ui.set("arm_rotation", 0);

let excavator = new GrExcavator({ x: -5, z: 5 });
world.add(excavator);
let e_ui = new AutoUI(excavator, {
  world,
  width: 300,
  where: cDiv,
  widthdiv: 1,
  adjusted: true,
});
e_ui.set("x", -5);
e_ui.set("z", 5);
e_ui.set("theta", 36);

let dumpTruck = new GrDumpTruck({ x: -5, z: -5 });
world.add(dumpTruck);
let d_ui = new AutoUI(dumpTruck, {
  world,
  width: 300,
  where: cDiv,
  widthdiv: 1,
  adjusted: true,
});
d_ui.set("x", -5);
d_ui.set("z", -5);
d_ui.set("theta", 36);

let forkLift = new GrForkLift({ x: 5, z: 5 });
world.add(forkLift);
let f_ui = new AutoUI(forkLift, {
  world,
  width: 300,
  where: cDiv,
  widthdiv: 1,
  adjusted: true,
});
f_ui.set("x", 5);
f_ui.set("z", 5);
f_ui.set("theta", 36);
f_ui.set("lift", 0.3);

let truckCrane = new GrTruckCrane({ x: 5, z: -5 });
world.add(truckCrane);
let t_ui = new AutoUI(truckCrane, {
  world,
  width: 300,
  where: cDiv,
  widthdiv: 1,
  adjusted: true,
});
t_ui.set("x", 5);
t_ui.set("z", -5);
t_ui.set("theta", 36);
t_ui.set("spin", 0);
t_ui.set("boom_lift", 0);
t_ui.set("boom_extend", 0);
t_ui.set("hook_drop", 0);
t_ui.set("outriggers", 0);

world.go();

// 2026 Workbook
