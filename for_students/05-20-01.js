// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";

let parentOfCanvas = document.getElementById("div1");
let world = new GrWorld({
  where: parentOfCanvas,
  groundplanesize: 10,
});

class MaterialMapDemo extends GrObject {
  constructor() {
    let group = new T.Group();
    super("MaterialMapDemo", group);

    const colorCanvas = document.createElement("canvas");
    colorCanvas.width = 512;
    colorCanvas.height = 256;
    const cctx = colorCanvas.getContext("2d");

    if (!cctx) {
      throw new Error("Could not create color canvas context");
    }

    // base color
    cctx.fillStyle = "#b86b2b";
    cctx.fillRect(0, 0, 512, 256);

    // decorative stripes
    for (let i = 0; i < 8; i++) {
      cctx.fillStyle = i % 2 === 0 ? "#d28a45" : "#8f4f1d";
      cctx.fillRect(i * 64, 0, 32, 256);
    }

    // horizontal band
    cctx.fillStyle = "rgba(255,220,170,0.35)";
    cctx.fillRect(0, 90, 512, 70);

    const colorTexture = new T.CanvasTexture(colorCanvas);
    colorTexture.colorSpace = T.SRGBColorSpace;

    // ===== make a roughness map =====
    // bright = rougher, dark = shinier
    const roughCanvas = document.createElement("canvas");
    roughCanvas.width = 512;
    roughCanvas.height = 256;
    const rctx = roughCanvas.getContext("2d");

    if (!rctx) {
      throw new Error("Could not create roughness canvas context");
    }

    // mostly medium rough
    rctx.fillStyle = "rgb(170,170,170)";
    rctx.fillRect(0, 0, 512, 256);

    // shiny vertical metal-like bands
    for (let i = 0; i < 8; i++) {
      rctx.fillStyle = i % 2 === 0 ? "rgb(40,40,40)" : "rgb(210,210,210)";
      rctx.fillRect(i * 64, 0, 32, 256);
    }

    // rough middle band
    rctx.fillStyle = "rgb(245,245,245)";
    rctx.fillRect(0, 85, 512, 86);

    const roughnessTexture = new T.CanvasTexture(roughCanvas);

    // ===== sphere =====
    const sphereGeom = new T.SphereGeometry(1.2, 64, 32);
    const sphereMat = new T.MeshStandardMaterial({
      map: colorTexture,
      roughnessMap: roughnessTexture,
      roughness: 1.0,
      metalness: 0.15,
    });

    const sphere = new T.Mesh(sphereGeom, sphereMat);
    sphere.position.y = 1.2;
    group.add(sphere);

    // ===== floor =====
    const floor = new T.Mesh(
      new T.CircleGeometry(3.5, 48),
      new T.MeshStandardMaterial({
        color: "#d9d9d9",
        roughness: 0.9,
        metalness: 0.0,
      }),
    );
    floor.rotation.x = -Math.PI / 2;
    floor.position.y = -1.5;
    group.add(floor);

    // ===== lights =====
    const ambient = new T.AmbientLight("white", 0.45);
    group.add(ambient);

    const pointLight = new T.PointLight("white", 25, 0, 2);
    pointLight.position.set(3, 2, 0);
    group.add(pointLight);

    // small sphere to show where the moving light is
    const lightBall = new T.Mesh(
      new T.SphereGeometry(0.08, 16, 16),
      new T.MeshBasicMaterial({ color: "white" }),
    );
    pointLight.add(lightBall);

    this.group = group;
    this.sphere = sphere;
    this.pointLight = pointLight;
  }

  stepWorld(delta, timeOfDay) {
    const t = timeOfDay / 1000;

    // rotate object so the texture/material effect is visible
    this.sphere.rotation.y = t * 0.7;
    this.sphere.rotation.x = 0.15 * Math.sin(t * 0.8);

    // move light so shiny vs rough parts are obvious
    const r = 3.2;
    this.pointLight.position.set(
      r * Math.cos(t),
      1.8 + 0.8 * Math.sin(t * 1.3),
      r * Math.sin(t),
    );
  }
}

world.add(new MaterialMapDemo());
world.go();
