// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";

import {
  HouseBuilding,
  ShopBuilding,
  PineTree,
  MarbleSkyscraper,
} from "./05-27-01-buildings.js";

let world = new GrWorld({
  groundplanesize: 30,
});

let house1 = new HouseBuilding({ x: -8, z: -4, size: 1.2 });
let house2 = new HouseBuilding({ x: -2, z: 5, size: 1 });
let shop1 = new ShopBuilding({ x: 6, z: -3, size: 1.3 });
let shop2 = new ShopBuilding({ x: 10, z: 6, size: 1 });

let tree1 = new PineTree({ x: -10, z: 8, size: 1.2 });
let tree2 = new PineTree({ x: -5, z: 9, size: 1 });
let tree3 = new PineTree({ x: 3, z: 9, size: 1.1 });
let tree4 = new PineTree({ x: 12, z: 9, size: 1.3 });

let skyscraper = new MarbleSkyscraper({ x: 15, z: 10, size: 1.5 });

world.add(house1);
world.add(house2);
world.add(shop1);
world.add(shop2);

world.add(tree1);
world.add(tree2);
world.add(tree3);
world.add(tree4);
world.add(skyscraper);
world.go();
