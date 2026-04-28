// @ts-check

import * as T from "three";
import { GrWorld } from "CS559-Framework/GrWorld.js";
import { GrObject } from "CS559-Framework/GrObject.js";
import * as InputHelpers from "CS559/inputHelpers.js";
import * as SimpleObjects from "CS559-Framework/SimpleObjects.js";
import { shaderMaterial } from "CS559-Framework/shaderHelper.js";

{
  let mydiv = document.getElementById("div1");

  let world = await GrWorld.new({
    width: mydiv ? 600 : 800,
    where: mydiv,
    webgpu: false,
  });

  let shaderMat = shaderMaterial("./06-29-02.vs", "./06-29-02.fs", {
    side: T.DoubleSide,
    uniforms: {
      fuzz: { value: 0.2 },
      time: { value: 0 },
    },
  });

  world.add(new SimpleObjects.GrSphere({ x: -2, y: 1, material: shaderMat }));
  world.add(
    new SimpleObjects.GrSquareSign({
      x: 2,
      y: 1,
      size: 1,
      material: shaderMat,
    }),
  );

  let fuzzSlider = new InputHelpers.LabelSlider("fuzz", {
    min: 0,
    max: 1.5,
    step: 0.01,
    initial: 0.2,
  });
  fuzzSlider.oninput = function () {
    shaderMat.uniforms.fuzz.value = fuzzSlider.value();
  };

  mydiv.appendChild(fuzzSlider.div);
  world.stepWorld = function (delta, timeOfDay) {
    shaderMat.uniforms.time.value += delta * 0.001;
  };
  world.go();
}

// 2026 Workbook
