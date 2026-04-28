// @ts-check
// Cars Exercise: Make a Car!
// You need to use the class software framework

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";
import { SimpleTruck, SportsCar } from "./06-02-01-2.js";

//

// make a world - be sure to place your vehicle in it!

let world = await GrWorld.new();

// place your vehicles into the world here
let truck = new SimpleTruck({ x: -3, y: 0, z: 0, size: 1 });
world.add(truck);

let car = new SportsCar({ x: 3, y: 0, z: 0, size: 1 });
world.add(car);

world.go();

// 2026 Workbook
