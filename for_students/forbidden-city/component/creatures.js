// @ts-check
//
// Forbidden City — Creatures
// ==========================
//
// Single canonical home for every animated/character GrObject under the
// "creature" umbrella in the Forbidden City scene:
//
//   - Dragon          (state-machine flight + smooth body wave)
//   - Phoenix         (Lissajous flight + tangent-locked orientation)
//   - ButterflySwarm  (transparent-wing swarm orbiting a yard)
//   - PalaceCat / PalaceDog / PalaceBird  (idle palace animals)
//   - JumpingFishPond (small ornamental pool with leaping fish)
//
// All animations are `stepWorld(delta)` driven; nothing here pokes the
// scene graph from outside hooks.

import * as T from "three";
import { GrObject } from "CS559-Framework/GrObject.js";

import {
  MAT,
  box,
  cyl,
  cone,
  sphere,
  makeCat,
  makeDog,
  makeBird,
  smoothstep,
} from "./utils.js";

const SEG_COUNT = 36;
const BODY_LENGTH = 13;
const WAVE_FREQ = 1.05;
const WAVE_PHASE_TOTAL = Math.PI * 1.65;

function _dragonSegRadius(u) {
  const ramp = 1 - Math.pow(u, 0.85);
  return 0.07 + 0.58 * ramp;
}

function _dragonDorsalH(u) {
  if (u > 0.96) return 0;
  return 0.04 + 0.36 * Math.sin(u * Math.PI * 0.95) * (1 - 0.45 * u);
}

function headingFromTangent(tx, tz) {
  return Math.atan2(tz, -tx);
}

function forwardFromHeading(heading) {
  return [-Math.cos(heading), Math.sin(heading)];
}

/** Shortest-arc lerp between two angles (handles ±π wrap). */
function lerpAngle(a, b, t) {
  let d = b - a;
  while (d > Math.PI) d -= 2 * Math.PI;
  while (d < -Math.PI) d += 2 * Math.PI;
  return a + d * t;
}

export class Dragon extends GrObject {
  /** @param {{x?:number, y?:number, z?:number, radius?:number, scale?:number, restY?:number, name?:string}} [opts] */
  constructor({
    x = 0,
    y = 16,
    z = -10,
    radius = 22,
    scale = 1.7,
    restY = -7,
    name,
  } = {}) {
    const orbit = new T.Group();
    orbit.position.set(x, y, z);

    const flyer = new T.Group();
    flyer.scale.setScalar(scale);
    orbit.add(flyer);

    const sharedSegGeom = new T.SphereGeometry(1, 14, 8);
    const sharedFinGeom = new T.ConeGeometry(1, 1, 4);
    const sharedSpikeGeom = new T.ConeGeometry(1, 1, 4);

    const segments = [];
    const segRadii = [];

    for (let i = 0; i < SEG_COUNT; i++) {
      const u = i / (SEG_COUNT - 1);
      const r = _dragonSegRadius(u);
      segRadii.push(r);

      const seg = new T.Mesh(sharedSegGeom, MAT.gold);
      seg.scale.setScalar(r);
      flyer.add(seg);
      segments.push(seg);

      const dh = _dragonDorsalH(u);
      if (dh > 0.05) {
        const fin = new T.Mesh(sharedFinGeom, MAT.deepRed);
        fin.scale.set(0.18, dh, 0.42);
        fin.position.y = 0.78;
        seg.add(fin);
      }

      if (i > 1 && i < SEG_COUNT - 4 && i % 2 === 0) {
        for (const sx of [-1, 1]) {
          const sc = new T.Mesh(sharedSpikeGeom, MAT.deepRed);
          sc.scale.set(0.1, 0.18, 0.16);
          sc.rotation.z = (sx * Math.PI) / 2;
          sc.position.set(sx * 0.78, 0, 0);
          seg.add(sc);
        }
      }
    }

    const head = new T.Group();
    const skull = new T.Mesh(new T.SphereGeometry(0.7, 18, 12), MAT.gold);
    skull.scale.set(1.0, 0.85, 1.4);
    head.add(skull);
    const snout = new T.Mesh(new T.SphereGeometry(0.45, 14, 10), MAT.gold);
    snout.scale.set(0.9, 0.7, 1.2);
    snout.position.set(0, -0.05, 0.85);
    head.add(snout);

    const upperJaw = new T.Mesh(new T.BoxGeometry(0.6, 0.1, 0.55), MAT.gold);
    upperJaw.position.set(0, -0.18, 0.95);
    head.add(upperJaw);
    const lowerJaw = new T.Mesh(
      new T.BoxGeometry(0.55, 0.08, 0.5),
      MAT.deepRed,
    );
    lowerJaw.position.set(0, -0.32, 0.95);
    head.add(lowerJaw);

    for (const sx of [-1, 1]) {
      head.add(cone(0.04, 0.12, MAT.ivory, sx * 0.16, -0.25, 1.15, 5));
      head.add(cone(0.04, 0.12, MAT.ivory, sx * 0.1, -0.25, 1.2, 5));
      const horn = cone(0.13, 0.95, MAT.ivory, sx * 0.25, 0.65, -0.2, 8);
      horn.rotation.z = sx * -0.35;
      horn.rotation.x = -0.3;
      head.add(horn);
      const tip = cone(0.06, 0.4, MAT.ivory, sx * 0.4, 1.25, -0.5, 6);
      tip.rotation.z = sx * -0.5;
      tip.rotation.x = -0.6;
      head.add(tip);
      head.add(sphere(0.1, MAT.deepRed, sx * 0.3, 0.15, 0.55, 8));
      head.add(sphere(0.05, MAT.black, sx * 0.3, 0.15, 0.62, 6));
    }

    const whiskers = [];
    for (const sx of [-1, 1]) {
      const w = box(1.6, 0.05, 0.05, MAT.ivory, sx * 0.45, -0.05, 0.8);
      w.rotation.z = sx * 0.4;
      head.add(w);
      whiskers.push(w);
    }
    const beard = new T.Mesh(new T.ConeGeometry(0.18, 0.6, 6), MAT.deepRed);
    beard.position.set(0, -0.5, 0.55);
    beard.rotation.x = Math.PI;
    head.add(beard);
    flyer.add(head);

    const tailGeom = new T.ConeGeometry(0.42, 1.1, 6);
    tailGeom.rotateZ(-Math.PI / 2);
    const tail = new T.Mesh(tailGeom, MAT.deepRed);
    flyer.add(tail);

    const limbs = [];
    for (let i = 0; i < 4; i++) {
      const L = new T.Group();
      L.add(cyl(0.1, 0.5, MAT.gold, 0, -0.25, 0, 8));
      L.add(sphere(0.18, MAT.gold, 0, -0.55, 0, 10));
      for (let c = 0; c < 4; c++) {
        const claw = cone(
          0.05,
          0.18,
          MAT.ivory,
          Math.cos((c * Math.PI) / 2) * 0.16,
          -0.7,
          Math.sin((c * Math.PI) / 2) * 0.16,
          6,
        );
        claw.rotation.x = Math.PI;
        L.add(claw);
      }
      flyer.add(L);
      limbs.push(L);
    }

    const rideAnchor = new T.Group();
    rideAnchor.rotation.y = -Math.PI / 2;
    rideAnchor.position.set(2.6, 1.2, 0);
    flyer.add(rideAnchor);

    super(name || "Golden Dragon Above the Throne", orbit);

    /* ============ STATE ========================================== */
    this.orbit = orbit;
    this.flyer = flyer;
    this.segments = segments;
    this._segRadii = segRadii;
    this.head = head;
    this.lowerJaw = lowerJaw;
    this.tail = tail;
    this.limbs = limbs;
    this.whiskers = whiskers;
    this.rideAnchor = rideAnchor;

    this.radius = radius;
    this.restY = restY;
    this.t = 0;

    this.rideable = rideAnchor;
    this.highlighted = true;
    /* Solo-view auto-follow: see predraw hook in 07-06-01.js */
    this.followInSolo = true;

    /* Reusable scratch vectors so stepWorld is allocation-free. */
    this._tmpM = new T.Matrix4();
    this._upY = new T.Vector3(0, 1, 0);
    this._zero = new T.Vector3(0, 0, 0);
    this._tmpV = new T.Vector3();
    this._tmpV2 = new T.Vector3();
    this._posVec = new T.Vector3(radius, 0, 0);
    this._prevPos = new T.Vector3(radius, 0, 0);

    /* State machine: circle -> descend -> rest -> takeoff. */
    this.state = "circle";
    this.stateTimer = 0;
    this.flightAngle = 0;
    this.angularSpeed = 0.16; // a touch slower for grace
    this.bodyAmplitude = 1.0;
    this.coilAmount = 0; // 0 = straight, 1 = fully coiled
    this.headingY = headingFromTangent(0, 1);
    this.landingHeading = 0;
    this.landingPos = new T.Vector3(); // captured at end of descend
    this._descendStartY = 0; // captured at end of circle
    this._spiralInner = 0.6;

    /* Phase durations (seconds).  rest is intentionally long so the
     * "observing" phase reads clearly to the viewer.                  */
    this.durations = { circle: 13, descend: 5.0, rest: 7.5, takeoff: 4.5 };
    /* Sub-phase windows inside rest. */
    this._restSettleDur = 1.8; // settle into coil
    this._restPreLiftDur = 1.3; // anticipate liftoff

    /* Spine smoothing: analytic targets go into _idealPos; _smoothPos
     * lerps toward them PLUS a kinematic coupling to the predecessor
     * so the tail visually follows the body with a graceful lag.     */
    this._idealPos = [];
    this._smoothPos = [];
    for (let i = 0; i < SEG_COUNT; i++) {
      this._idealPos.push(new T.Vector3());
      this._smoothPos.push(new T.Vector3());
    }
    /** Local +X is each sphere segment's nominal "head→tail" axis. */
    this._fwdRef = new T.Vector3(1, 0, 0);
    this._quatSeg = new T.Quaternion();
    this._idealDelta = new T.Vector3();
    this._followTar = new T.Vector3();
    this._smoothSpineReady = false;

    /* Limb anchor segment indices.  Limbs cluster on the front half
     * so the long tapered tail trails free behind them.              */
    this._limbAnchors = [5, 9, 16, 22];
  }

  /** Live altitude wave used during the circle phase.  Shared by
   *  descend/takeoff so the altitude blend is C¹-continuous through
   *  every state transition (no Y "snap" at the boundaries).         */
  _circleAltitude() {
    return Math.sin(this.t * 0.42) * 1.2 + Math.sin(this.t * 1.05) * 0.22;
  }

  stepWorld(delta) {
    const dt = delta / 1000;
    this.t += dt;
    this.stateTimer += dt;

    /* ================ STATE MACHINE ==============================
     *   circle  → graceful orbit above the throne
     *   descend → SAME parametric circle, with R shrinking and Y
     *             dropping from circle altitude to restY.  Angular
     *             motion never stops, so the dragon spirals inward
     *             instead of "floating back" along a Bezier.
     *   rest    → hover at the spiral endpoint with three-stage
     *             coil/observe/prelift micro-FSM (head observes the
     *             courtyard).
     *   takeoff → reverse spiral: R grows back to orbit radius, Y
     *             rises back to live altitude.  Angular motion
     *             continues smoothly, so the takeoff IS the next
     *             circle phase already in progress.
     * The same orbit tangent drives heading throughout, which means
     * the body ALWAYS uses the same S-shaped wave + head-leads logic
     * — no movement-style switch when landing/taking off.
     * ============================================================== */
    switch (this.state) {
      case "circle": {
        this.flightAngle += dt * this.angularSpeed;
        /* Subtle radius + altitude breathing makes the orbit feel
         * organic without wandering far from the throne axis.        */
        const Rwobble = 1.0 + Math.sin(this.t * 0.18) * 0.04;
        const R = this.radius * Rwobble;
        const altWave = this._circleAltitude();
        this._posVec.set(
          Math.cos(this.flightAngle) * R,
          altWave,
          Math.sin(this.flightAngle) * R,
        );
        this.headingY = headingFromTangent(
          -Math.sin(this.flightAngle),
          Math.cos(this.flightAngle),
        );
        this.bodyAmplitude = 1.0;
        this.coilAmount = 0;

        if (this.stateTimer >= this.durations.circle) {
          /* Cache the live altitude so descend can interpolate from
           * exactly here — no Y discontinuity at the boundary.       */
          this._descendStartY = this._posVec.y;
          this.state = "descend";
          this.stateTimer = 0;
        }
        break;
      }

      case "descend": {
        /* SPIRAL DESCENT: keep angular motion going, shrink the
         * radius and lower the altitude smoothly.                    */
        this.flightAngle += dt * this.angularSpeed;
        const tRaw = this.stateTimer / this.durations.descend;
        const t = smoothstep(tRaw);

        const Rin = this._spiralInner;
        const R = this.radius * (1 - t) + Rin * t;
        const Y = this._descendStartY * (1 - t) + this.restY * t;

        this._posVec.set(
          Math.cos(this.flightAngle) * R,
          Y,
          Math.sin(this.flightAngle) * R,
        );
        /* Heading STILL comes from the orbit tangent — same formula
         * as circle — so the dragon never "switches" motion style.  */
        this.headingY = headingFromTangent(
          -Math.sin(this.flightAngle),
          Math.cos(this.flightAngle),
        );

        /* Body wave stays active during descent, just attenuating
         * gently so the landing settles instead of flailing.        */
        this.bodyAmplitude = 1.0 - 0.55 * t;
        /* Begin coiling subtly during the last 35 % of descent so
         * the landing reads as a graceful settle, not a thump.      */
        const coilT = Math.max(0, (tRaw - 0.65) / 0.35);
        this.coilAmount = smoothstep(coilT) * 0.4;

        if (this.stateTimer >= this.durations.descend) {
          /* Capture the spiral endpoint as the rest "landing" pos
           * and heading.  Coil wraps around THIS point, NOT (0,0,0). */
          this.landingPos.copy(this._posVec);
          this.landingHeading = this.headingY;
          this.state = "rest";
          this.stateTimer = 0;
        }
        break;
      }

      case "rest": {
        /* Tiny vertical breathing motion ON TOP of the captured
         * landing position so the dragon hovers at the spiral
         * endpoint, not at the throne origin.                        */
        const breath = Math.sin(this.t * 1.05) * 0.07;
        this._posVec.set(
          this.landingPos.x,
          this.landingPos.y + breath,
          this.landingPos.z,
        );
        this.headingY = this.landingHeading;

        /* Three-stage rest:
         *   settle  (first  ~1.8s) : coil 0.32 → 1.0, amp 0.35 → 0.15
         *   observe (middle)       : coil = 1.0,      amp = 0.15
         *   prelift (last  ~1.3s)  : coil 1.0 → 0.4,  amp 0.15 → 0.55
         */
        const restDur = this.durations.rest;
        const settleDur = this._restSettleDur;
        const liftDur = this._restPreLiftDur;
        let coil, amp;
        if (this.stateTimer < settleDur) {
          const v = smoothstep(this.stateTimer / settleDur);
          coil = 0.32 + 0.68 * v;
          amp = 0.35 - 0.2 * v;
        } else if (this.stateTimer > restDur - liftDur) {
          const v = smoothstep(
            (this.stateTimer - (restDur - liftDur)) / liftDur,
          );
          coil = 1.0 - 0.6 * v;
          amp = 0.15 + 0.4 * v;
        } else {
          coil = 1.0;
          amp = 0.15;
        }
        this.bodyAmplitude = amp;
        this.coilAmount = coil;

        if (this.stateTimer >= this.durations.rest) {
          this.state = "takeoff";
          this.stateTimer = 0;
        }
        break;
      }

      case "takeoff": {
        /* SPIRAL TAKEOFF: reverse of descend.  Same parametric circle,
         * R grows from the inner spiral radius back to the orbit
         * radius and Y rises from restY back to the live circle
         * altitude.  Angular motion continues seamlessly into circle. */
        this.flightAngle += dt * this.angularSpeed;
        const tRaw = this.stateTimer / this.durations.takeoff;
        const t = smoothstep(tRaw);

        const Rin = this._spiralInner;
        const R = Rin * (1 - t) + this.radius * t;
        /* End-of-takeoff Y MUST equal the circle's live altWave so
         * the next circle frame sees zero Y discontinuity.            */
        const Y = this.restY * (1 - t) + this._circleAltitude() * t;

        this._posVec.set(
          Math.cos(this.flightAngle) * R,
          Y,
          Math.sin(this.flightAngle) * R,
        );
        this.headingY = headingFromTangent(
          -Math.sin(this.flightAngle),
          Math.cos(this.flightAngle),
        );

        this.bodyAmplitude = 0.55 + 0.45 * t;
        this.coilAmount = (1 - t) * 0.4;

        if (this.stateTimer >= this.durations.takeoff) {
          this.state = "circle";
          this.stateTimer = 0;
        }
        break;
      }
    }

    /* ===== Forward-velocity safety net =====
     * If the analytic state ever yields a heading that disagrees with
     * the actual frame-to-frame velocity by more than 90°, the dragon
     * would visually slide backward.  Rotate heading 180° so head
     * always leads the motion vector.                                */
    const vx = this._posVec.x - this._prevPos.x;
    const vz = this._posVec.z - this._prevPos.z;
    if (vx * vx + vz * vz > 1e-4) {
      const fwd = forwardFromHeading(this.headingY);
      if (fwd[0] * vx + fwd[1] * vz < 0) {
        this.headingY += Math.PI;
      }
    }
    this._prevPos.copy(this._posVec);

    this.flyer.position.copy(this._posVec);
    this.flyer.rotation.y = this.headingY;

    /* ============ BODY WAVE ===================================== */
    this._updateBody();
  }

  _updateBody() {
    const A = this.bodyAmplitude;
    const C = this.coilAmount;
    const N = this.segments.length;

    /* ---- Analytic ideal positions ---------------------------------
     * Body extends from head (u=0, x=0) toward tail (u=1, x≈BODY_LENGTH)
     * along flyer +X.  Flyer rotation aligns local -X with motion, so
     * +X is the trailing/behind direction in world space — body
     * trails the head, never leads.
     *
     * Wave shape:
     *   - sway in flyer Z (lateral), lift in flyer Y (vertical)
     *   - phase delay  u · WAVE_PHASE_TOTAL  →  wave PROPAGATES head→tail
     *   - amplitude shape sin(πu)  → 0 at ends, max in mid-body
     *     (graceful, no whipping at the head, no jitter at the tail tip)
     *   - coil offset (active during rest) wraps the body around the
     *     head in a flat spiral; body length compresses as we coil so
     *     the dragon visibly settles instead of pancaking.
     * --------------------------------------------------------------- */
    const tau = this.t * WAVE_FREQ;
    for (let i = 0; i < N; i++) {
      const u = i / (N - 1);
      const phase = u * WAVE_PHASE_TOTAL;
      /* sin(πu) gives 0 at head/tail, 1 at mid-body — keeps the head
       * stable as the motion source and prevents whip-cracking the
       * tail tip.                                                    */
      const ampShape = 0.4 + 0.6 * Math.sin(u * Math.PI);

      const compress = 1 - 0.45 * C;
      const baseX = u * BODY_LENGTH * compress;

      const sway = Math.sin(tau - phase) * 1.55 * A * ampShape;
      const lift = Math.cos(tau * 0.62 - phase * 0.85) * 0.55 * A * ampShape;

      let coilX = 0,
        coilZ = 0;
      if (C > 0.001) {
        const ca = u * Math.PI * 1.55;
        const cr = (0.45 + u * 0.85) * C;
        coilX = (1 - Math.cos(ca)) * cr;
        coilZ = Math.sin(ca) * cr * 1.45;
      }

      this._idealPos[i].set(baseX + coilX, lift, sway + coilZ);

      /* Per-segment scale = taper × very subtle breathing pulse. */
      const breath = 1 + Math.sin(this.t * 1.6 + u * 5) * 0.025;
      this.segments[i].scale.setScalar(this._segRadii[i] * breath);
    }

    /* ---- Smoothing chain (head-snap, tail-lag) --------------------
     * Segment 0 (head) snaps to its analytic ideal so the head matches
     * the motion exactly.  Each subsequent segment lerps toward both
     * (a) its own ideal AND (b) the previous SMOOTHED segment plus the
     * ideal-delta.  This dual pull preserves shape without rigid
     * distance constraints — the tail follows naturally with a
     * perceptible lag, never drifting backward.                      */
    if (!this._smoothSpineReady) {
      for (let i = 0; i < N; i++) this._smoothPos[i].copy(this._idealPos[i]);
      this._smoothSpineReady = true;
    }
    this._smoothPos[0].copy(this._idealPos[0]);
    const towardIdeal = 0.28;
    const chainPull = 0.22;
    for (let i = 1; i < N; i++) {
      this._smoothPos[i].lerp(this._idealPos[i], towardIdeal);
    }
    for (let i = 1; i < N; i++) {
      this._idealDelta.subVectors(this._idealPos[i], this._idealPos[i - 1]);
      this._followTar.copy(this._smoothPos[i - 1]).add(this._idealDelta);
      this._smoothPos[i].lerp(this._followTar, chainPull);
    }
    for (let i = 0; i < N; i++) {
      this.segments[i].position.copy(this._smoothPos[i]);
    }

    /* ---- Spine tangents → segment quaternions ---------------------
     * Align each segment's local +X with the chain direction so the
     * body reads as one continuous curve. setFromUnitVectors with a
     * fixed reference vector keeps each segment's roll consistent
     * (no twisting). The world-up clamp prevents corkscrew artifacts
     * if the spine briefly goes near-vertical.                       */
    for (let i = 0; i < N; i++) {
      if (i < N - 1) {
        this._tmpV.subVectors(this._smoothPos[i + 1], this._smoothPos[i]);
      } else {
        this._tmpV.subVectors(this._smoothPos[i], this._smoothPos[i - 1]);
      }
      if (this._tmpV.lengthSq() < 1e-8) this._tmpV.set(1, 0, 0);
      else this._tmpV.normalize();
      if (Math.abs(this._tmpV.dot(this._upY)) > 0.95) {
        this._tmpV.set(1, 0, 0);
      }
      this._quatSeg.setFromUnitVectors(this._fwdRef, this._tmpV);
      this.segments[i].quaternion.copy(this._quatSeg);
    }

    /* ---- Head -----------------------------------------------------
     * Sit just in front of segment 0 (motion-forward = flyer -X).
     * head.local +Z is its snout direction; we lookAt against headDir
     * (which points from head into body) so +Z winds up opposite of
     * the body direction = motion-forward.                            */
    const headBase = this._smoothPos[0];
    const headDir = this._tmpV.copy(this._smoothPos[1]).sub(headBase);
    if (headDir.lengthSq() < 1e-8) headDir.set(1, 0, 0);
    else headDir.normalize();
    this.head.position.copy(headBase).addScaledVector(headDir, -0.55);
    this._tmpM.lookAt(this._zero, headDir, this._upY);
    this.head.quaternion.setFromRotationMatrix(this._tmpM);

    /* Layer the gaze / observation behavior on top of base orientation. */
    this._applyHeadGaze();

    /* Lower jaw breathes / chews — slower while resting. */
    const jawHz = this.state === "rest" ? 1.4 : 3.2;
    this.lowerJaw.position.y = -0.32 + Math.sin(this.t * jawHz) * 0.04;

    /* ---- Tail tip -------------------------------------------------
     * Tail must align with the spine direction at the last segment
     * (consistent with how body segments are oriented).  The cone
     * geometry was pre-rotated so its APEX is at local +X and its
     * BASE is at local -X.  We then use setFromUnitVectors to map
     * local +X onto the tailward spine tangent, exactly the same
     * formula the body segments use.  This is what fixes the previous
     * "tail cone pointing up" bug — Object3D.lookAt() with an upY
     * argument was forcing the cone's old +Y axis (its apex) to align
     * with world up regardless of the spine direction.               */
    const N1 = N - 1;
    /* dir from previous segment to last segment = tailward spine
     * tangent. Equivalent to (-)dirToHead. We orient local +X along
     * this so the apex points away from the head (= the actual tail
     * tip of the silhouette). The base of the cone stays adjacent to
     * the body, exactly as the user described.                       */
    this._tmpV2.subVectors(this._smoothPos[N1], this._smoothPos[N1 - 1]);
    if (this._tmpV2.lengthSq() < 1e-8) this._tmpV2.set(1, 0, 0);
    else this._tmpV2.normalize();
    this._quatSeg.setFromUnitVectors(this._fwdRef, this._tmpV2);
    this.tail.quaternion.copy(this._quatSeg);
    /* Push the cone forward by half its height so the BASE sits at
     * the last segment and the APEX extends out along the spine.    */
    this.tail.position
      .copy(this._smoothPos[N1])
      .addScaledVector(this._tmpV2, 0.55);

    /* ---- Limbs ---------------------------------------------------- */
    const swingMag = this.state === "rest" ? 0.08 : 0.42;
    for (let i = 0; i < this.limbs.length; i++) {
      const segPos = this.segments[this._limbAnchors[i]].position;
      this.limbs[i].position.set(segPos.x, segPos.y - 0.55, segPos.z);
      this.limbs[i].rotation.z = Math.sin(this.t * 3 + i * 1.7) * swingMag;
    }

    /* Whiskers — calmer at rest, livelier in flight. */
    const whiskAmp = this.state === "rest" ? 0.18 : 0.4;
    this.whiskers.forEach((w, i) => {
      w.rotation.y = Math.sin(this.t * 4 + i) * whiskAmp;
    });
  }

  /**
   * Subtle head-tracking motion layered on top of the spine-derived
   * lookAt() base orientation.
   *
   *   - Flight states: tiny periodic bob & yaw, "alive but composed".
   *   - Rest:          STRONG downward pitch so the snout clearly
   *                    looks at the courtyard, plus a slow left-right
   *                    yaw sweep ("scanning the people below").
   *                    Both gates pass through smoothstep ease-in
   *                    during the settle sub-phase and ease-out during
   *                    the prelift sub-phase, so the observation pose
   *                    fades cleanly into / out of the flight pose.
   *                    This is what guarantees the ride camera sees a
   *                    visible downward tilt during rest.
   */
  _applyHeadGaze() {
    if (this.state === "rest") {
      const restDur = this.durations.rest;
      const settleDur = this._restSettleDur;
      const liftDur = this._restPreLiftDur;

      /* Ease IN over the settle window, full strength through the
       * observe window, ease OUT over the prelift window.            */
      let blend;
      if (this.stateTimer < settleDur) {
        blend = smoothstep(this.stateTimer / settleDur);
      } else if (this.stateTimer > restDur - liftDur) {
        const v = (this.stateTimer - (restDur - liftDur)) / liftDur;
        blend = 1 - smoothstep(v);
      } else {
        blend = 1;
      }

      const restT = this.stateTimer / restDur;
      /* Slow left-right sweep with a tiny secondary harmonic so the
       * gaze never feels mechanical or robotically periodic.        */
      const yaw =
        Math.sin(restT * Math.PI * 2.0) * 0.55 +
        Math.sin(restT * Math.PI * 4.7 + 0.3) * 0.08;
      /* IMPORTANT: in Three.js right-handed convention, rotateX(+θ)
       * tips the head's local +Z (snout) toward world -Y, i.e. DOWN.
       * The previous version used a NEGATIVE pitch which tilted the
       * snout UP — that was the actual reason the dragon appeared to
       * never look at the courtyard.  We use a POSITIVE pitch (~23°)
       * with a small slow wobble for liveliness.                    */
      const pitch = 0.4 + Math.sin(restT * Math.PI * 1.6) * 0.08;

      this.head.rotateY(yaw * blend);
      this.head.rotateX(pitch * blend);
    } else {
      /* Flight pose: very small periodic bob, never enough to
       * destabilize the ride camera.                                 */
      this.head.rotateY(Math.sin(this.t * 0.7) * 0.15);
      this.head.rotateX(Math.sin(this.t * 0.55) * 0.08);
    }
  }

  lookFromLookAt() {
    this.orbit.updateMatrixWorld(true);
    const wx = this.orbit.position.x + this._posVec.x;
    const wy = this.orbit.position.y + this._posVec.y;
    const wz = this.orbit.position.z + this._posVec.z;
    /* Motion-forward unit vector in world space. */
    const fwdX = -Math.cos(this.headingY);
    const fwdZ = Math.sin(this.headingY);
    /* Right-perpendicular (90° clockwise from forward in the xz plane). */
    const rgtX = fwdZ;
    const rgtZ = -fwdX;
    const D = 18;
    const H = 8;
    return [
      wx + fwdX * D * 0.55 + rgtX * D * 0.85,
      wy + H,
      wz + fwdZ * D * 0.55 + rgtZ * D * 0.85,
      /* LookAt biased toward the trailing body (rule of thirds). */
      wx - fwdX * 1.5,
      wy + 0.8,
      wz - fwdZ * 1.5,
    ];
  }
}

/* =========================================================================
 *  PHOENIX
 *  Lissajous figure-eight flight. Orientation comes from the numerically
 *  differentiated path tangent so motion AND facing share a single source
 *  of truth (no orientation drift). Tail feathers ripple via vertex
 *  displacement; wings flap in unison.
 * ========================================================================= */

const PHOENIX_SPEED_HZ = 0.07; // base loop frequency
const PHOENIX_SAMPLE_DT = 0.04; // tangent sampling delta (seconds)

export class Phoenix extends GrObject {
  /** @param {{y?:number, radius?:number, speed?:number, name?:string}} [opts] */
  constructor({ y = 22, radius = 30, speed = PHOENIX_SPEED_HZ, name } = {}) {
    const root = new T.Group();
    root.position.y = y;

    const flyer = new T.Group();
    root.add(flyer);

    const body = sphere(0.55, MAT.cinnabar, 0, 0, 0, 16);
    body.scale.set(1.6, 0.95, 0.95);
    flyer.add(body);

    const breast = sphere(0.3, MAT.gold, 0.55, -0.05, 0, 12);
    breast.scale.set(0.8, 0.8, 0.7);
    flyer.add(breast);

    const head = new T.Group();
    head.add(sphere(0.32, MAT.cinnabar, 0, 0, 0, 14));
    head.add(sphere(0.06, MAT.black, 0.12, 0.08, 0.2, 8));
    head.add(sphere(0.06, MAT.black, 0.12, 0.08, -0.2, 8));
    const beak = cone(0.1, 0.3, MAT.gold, 0.3, -0.04, 0, 6);
    beak.rotation.z = -Math.PI / 2;
    head.add(beak);
    for (let i = 0; i < 3; i++) {
      const c = cone(
        0.07,
        0.32,
        [MAT.deepRed, MAT.lemon, MAT.purple][i],
        -0.05 + i * 0.1,
        0.32 - i * 0.05,
        0,
        5,
      );
      c.rotation.z = -0.3 - i * 0.2;
      head.add(c);
    }
    head.position.set(0.95, 0.12, 0);
    flyer.add(head);

    const tailPivot = new T.Group();
    tailPivot.position.set(-0.9, 0, 0);
    flyer.add(tailPivot);
    const tailFeathers = [];
    const tailColors = [
      MAT.deepRed,
      MAT.gold,
      MAT.orange,
      MAT.purple,
      MAT.lemon,
    ];
    for (let i = 0; i < 5; i++) {
      const f = new T.Mesh(
        new T.PlaneGeometry(2.6, 0.35, 14, 1),
        tailColors[i],
      );
      f.material.side = T.DoubleSide;
      f.rotation.y = Math.PI / 2;
      f.position.set(-1.3, 0, (i - 2) * 0.18);
      const eye = sphere(0.1, MAT.gold, -2.4, 0, (i - 2) * 0.18, 8);
      f.add(eye);
      tailPivot.add(f);
      tailFeathers.push({ mesh: f, phase: i * 0.7 });
    }

    const wings = [];
    for (const sz of [-1, 1]) {
      const w = new T.Group();
      const f1 = box(0.7, 0.05, 1.2, MAT.gold, 0, 0, sz * 0.7);
      const f2 = box(0.5, 0.05, 0.9, MAT.deepRed, 0, 0.05, sz * 1.15);
      const f3 = box(0.3, 0.05, 0.7, MAT.cinnabar, 0, 0.1, sz * 1.55);
      const tipFlare = new T.Mesh(new T.PlaneGeometry(1.0, 0.8), MAT.lemon);
      tipFlare.rotation.x = Math.PI / 2;
      tipFlare.position.set(0, 0.1, sz * 1.5);
      w.add(f1, f2, f3, tipFlare);
      w.position.set(0, 0.1, 0);
      flyer.add(w);
      wings.push({ wing: w, sign: sz });
    }

    super(name || "Imperial Phoenix Above the Palace", root);

    this.flyer = flyer;
    this.head = head;
    this.tailPivot = tailPivot;
    this.tailFeathers = tailFeathers;
    this.wings = wings;
    this.radius = radius;
    this.speed = speed;
    this.t = 0;
    this.rideable = flyer;
    this.highlighted = false;
    this.followInSolo = true;
  }

  /** Lissajous figure-eight position at time t. */
  _samplePos(time, out) {
    const a = time * this.speed * 2 * Math.PI;
    out.set(
      Math.cos(a) * this.radius,
      Math.sin(a * 2) * 2.0,
      Math.sin(a * 2) * (this.radius * 0.6),
    );
    return out;
  }

  stepWorld(delta) {
    this.t += delta / 1000;

    const here = new T.Vector3();
    const ahead = new T.Vector3();
    this._samplePos(this.t, here);
    this._samplePos(this.t + PHOENIX_SAMPLE_DT, ahead);

    /* Numerical tangent → orientation. Same formula drives motion AND
     * facing, guaranteeing they can never get out of sync.            */
    const tan = ahead.clone().sub(here);
    if (tan.lengthSq() < 1e-6) tan.set(1, 0, 0);
    tan.normalize();

    this.flyer.position.copy(here);
    this.flyer.rotation.y = Math.atan2(-tan.z, tan.x);

    this.wings.forEach(({ wing, sign }) => {
      wing.rotation.x = Math.sin(this.t * 6) * 0.7 * sign;
    });

    /* Tail feathers ripple along their length (vertex displacement). */
    this.tailFeathers.forEach(({ mesh, phase }) => {
      const pos = mesh.geometry.attributes.position;
      for (let i = 0; i < pos.count; i++) {
        const x = pos.getX(i);
        pos.setZ(i, Math.sin(this.t * 3 + x * 1.5 + phase) * 0.18);
      }
      pos.needsUpdate = true;
    });
    this.tailPivot.rotation.y = Math.sin(this.t * 1.2) * 0.18;

    this.head.rotation.y = Math.sin(this.t * 1.3) * 0.4;
    this.head.position.y = 0.12 + Math.sin(this.t * 2.4) * 0.05;
  }
}

/* =========================================================================
 *  BUTTERFLY SWARM
 *  Wings use transparent mats + depthWrite=false + elevated renderOrder so
 *  narrow planes aren't lost behind translucent ground meshes. The swarm
 *  root sits at optional baseYOffset (default clears side-palace
 *  rooflines). Each butterfly bobs in a 0.5–1.2 m tall band measured from
 *  that root.
 * ========================================================================= */

function butterflyWingMaterial(src) {
  const m = /** @type {T.MeshStandardMaterial} */ (src.clone());
  m.transparent = true;
  m.opacity = 0.94;
  m.depthWrite = false;
  m.alphaTest = 0.04;
  return m;
}

function butterflyBodyMaterial() {
  const m = MAT.black.clone();
  m.transparent = true;
  m.opacity = 0.96;
  m.depthWrite = false;
  return m;
}

export class ButterflySwarm extends GrObject {
  /**
   * @param {{ x?:number, z?:number, count?:number, radius?:number, baseYOffset?:number, name?:string }} [opts]
   */
  constructor({
    x = 0,
    z = 0,
    count = 8,
    radius = 3,
    baseYOffset = 3.0,
    name,
  } = {}) {
    const g = new T.Group();
    g.position.set(x, baseYOffset, z);

    const colors = [
      MAT.pink,
      MAT.lemon,
      MAT.purple,
      MAT.orange,
      MAT.teal,
      MAT.rose,
    ];
    const butterflies = [];
    const R = 60;
    for (let i = 0; i < count; i++) {
      const b = new T.Group();

      const body = new T.Mesh(
        new T.BoxGeometry(0.05, 0.05, 0.18),
        butterflyBodyMaterial(),
      );
      body.renderOrder = R;
      b.add(body);

      const wingMat = butterflyWingMaterial(colors[i % colors.length]);
      const wGeom = new T.PlaneGeometry(0.32, 0.4);
      const leftWing = new T.Mesh(wGeom, wingMat);
      leftWing.material.side = T.DoubleSide;
      leftWing.position.x = -0.16;
      leftWing.renderOrder = R + 1;
      const rightWing = new T.Mesh(wGeom, wingMat);
      rightWing.material.side = T.DoubleSide;
      rightWing.position.x = 0.16;
      rightWing.renderOrder = R + 1;
      b.add(leftWing, rightWing);
      g.add(b);

      const hMin = 0.5 + (i / Math.max(count - 1, 1)) * 0.7;
      butterflies.push({
        body: b,
        leftWing,
        rightWing,
        phase: i * 0.71,
        baseRadius: radius * (0.65 + (i % 3) * 0.18),
        speed: 0.75 + (i % 5) * 0.07,
        hMin,
      });
    }

    super(name || `Butterfly Swarm (${x.toFixed(1)},${z.toFixed(1)})`, g);
    this.butterflies = butterflies;
    this.t = 0;
  }

  stepWorld(delta) {
    this.t += delta / 1000;
    this.butterflies.forEach((bf) => {
      const a = this.t * bf.speed + bf.phase;
      const r = bf.baseRadius + Math.sin(this.t * 1.15 + bf.phase) * 0.35;
      const bob = Math.sin(this.t * 2.25 + bf.phase) * 0.22;
      bf.body.position.set(Math.cos(a) * r, bf.hMin + bob, Math.sin(a) * r);
      bf.body.rotation.y = -a + Math.PI / 2;

      const flap = Math.sin(this.t * 18 + bf.phase) * 0.7;
      bf.leftWing.rotation.y = flap;
      bf.rightWing.rotation.y = -flap;
    });
  }
}

/* =========================================================================
 *  PALACE ANIMALS — lightweight fauna that brings the courtyards to life:
 *    PalaceCat:   sits, swishes its tail, occasionally turns its head
 *    PalaceDog:   walks back-and-forth along a short path
 *    PalaceBird:  hops on the ground and flaps wings briefly
 *
 *  All movements are pre-computed, sin-based, short-loop. No
 *  pathfinding, no per-frame randomness.
 * ========================================================================= */

export class PalaceCat extends GrObject {
  /** @param {{x?:number, z?:number, faceY?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, faceY = 0, name } = {}) {
    const built = makeCat();
    built.group.position.set(x, 0, z);
    built.group.rotation.y = faceY;
    super(name || `Palace Cat (${x.toFixed(1)},${z.toFixed(1)})`, built.group);
    this.head = built.head;
    this.tail = built.tail;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    this.tail.rotation.y = Math.sin(this.t * 1.7) * 0.5;
    this.tail.rotation.x = Math.sin(this.t * 2.2) * 0.18;
    this.head.rotation.y = Math.sin(this.t * 0.6) * 0.6;
    this.head.rotation.z = Math.sin(this.t * 0.4) * 0.05;
    this.objects[0].position.y = Math.abs(Math.sin(this.t * 1.1)) * 0.02;
  }
}

export class PalaceDog extends GrObject {
  /** @param {{x?:number, z?:number, faceY?:number, range?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, faceY = 0, range = 2.5, name } = {}) {
    const built = makeDog();
    const root = new T.Group();
    root.position.set(x, 0, z);
    root.rotation.y = faceY;
    root.add(built.group);
    super(name || `Palace Dog (${x.toFixed(1)},${z.toFixed(1)})`, root);
    this.dog = built.group;
    this.head = built.head;
    this.tail = built.tail;
    this.legs = built.legs;
    this.range = range;
    this.t = Math.random() * 5;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    const phase = this.t * 1.0;
    const u = Math.sin(phase);
    this.dog.position.x = u * this.range;
    this.dog.rotation.y = Math.cos(phase) > 0 ? 0 : Math.PI;
    const swing = Math.cos(this.t * 5) * 0.6;
    this.legs[0].rotation.x = swing;
    this.legs[1].rotation.x = -swing;
    this.legs[2].rotation.x = -swing;
    this.legs[3].rotation.x = swing;
    this.head.rotation.x = Math.sin(this.t * 5) * 0.08;
    this.tail.rotation.y = Math.sin(this.t * 7) * 1.0;
  }
}

export class PalaceBird extends GrObject {
  /** @param {{x?:number, z?:number, faceY?:number, color?:number, name?:string}} [opts] */
  constructor({ x = 0, z = 0, faceY = 0, color = 0, name } = {}) {
    const built = makeBird({ matIndex: color });
    built.group.position.set(x, 0, z);
    built.group.rotation.y = faceY;
    super(name || `Palace Bird (${x.toFixed(1)},${z.toFixed(1)})`, built.group);
    this.body = built.body;
    this.wingL = built.wingL;
    this.wingR = built.wingR;
    this.head = built.head;
    this.t = Math.random() * 5;
    this._baseY = built.body.position.y;
  }
  stepWorld(delta) {
    this.t += delta / 1000;
    const cycle = (this.t * 0.4) % 1;
    let hopY = 0;
    if (cycle < 0.3) {
      const u = cycle / 0.3;
      hopY = Math.sin(u * Math.PI) * 0.18;
    }
    this.body.position.y = this._baseY + hopY;
    const flap = cycle < 0.3 ? Math.sin(cycle * 30) * 0.7 : 0;
    this.wingL.rotation.y = flap;
    this.wingR.rotation.y = -flap;
    this.head.rotation.y = Math.sin(this.t * 3.5) * 0.4;
  }
}

/* =========================================================================
 *  JUMPING FISH POND — small ornamental pool with low-poly fish that
 *  swim underwater, periodically arc above the surface, and ring-splash.
 * ========================================================================= */

export class JumpingFishPond extends GrObject {
  /**
   * @param {{
   *   x?:number, z?:number, rx?:number, rz?:number, name?:string,
   *   fishCount?:number,
   * }} [opts]
   */
  constructor({ x = 0, z = 0, rx = 1.85, rz = 2.2, name, fishCount = 2 } = {}) {
    /** @param {number} s */
    function seedNum(s) {
      let v = Math.floor(Math.abs(s) * 1e6) % 2147483647 || 881;
      return () => {
        v = (v * 16807) % 2147483647;
        return (v % 65536) / 65536;
      };
    }

    /** @param {T.Material} mat */
    function fishMeshGroup(mat) {
      const root = new T.Group();
      const body = new T.Mesh(new T.ConeGeometry(0.09, 0.28, 3), mat);
      body.rotation.z = Math.PI / 2;
      body.position.set(0.06, 0, 0);
      root.add(body);
      const tail = new T.Mesh(new T.ConeGeometry(0.06, 0.14, 3), mat);
      tail.rotation.z = -Math.PI / 2;
      tail.position.set(-0.12, 0, 0);
      root.add(tail);
      return root;
    }

    const g = new T.Group();

    const rim = new T.Mesh(
      new T.RingGeometry(
        Math.min(rx, rz) * 0.92,
        Math.min(rx, rz) * 0.92 + 0.35,
        26,
      ),
      MAT.greyStone,
    );
    rim.rotation.x = -Math.PI / 2;
    rim.position.y = 0.19;
    g.add(rim);

    const wm = MAT.water.clone();
    wm.transparent = true;
    wm.opacity = 0.68;
    wm.depthWrite = false;
    const water = new T.Mesh(new T.CircleGeometry(1, 32), wm);
    water.rotation.x = -Math.PI / 2;
    water.position.y = 0.155;
    water.scale.set(rx, rz, 1);
    g.add(water);

    const fishMeshes = [];
    const ripples = [];
    const rnd = seedNum(x * 997 + z * 1009);
    for (let i = 0; i < fishCount; i++) {
      const hue = rnd();
      const m =
        hue < 0.33
          ? MAT.orange.clone()
          : hue < 0.66
            ? MAT.lemon.clone()
            : MAT.emerald.clone();
      const fg = fishMeshGroup(m);
      fg.position.y = -0.04;
      g.add(fg);
      fishMeshes.push({
        mesh: fg,
        phase: rnd() * 6 + i * 1.9,
        yaw: rnd() * Math.PI * 2,
      });

      const ringMat = new T.MeshBasicMaterial({
        color: "#9ecfff",
        transparent: true,
        opacity: 0,
        depthWrite: false,
        side: T.DoubleSide,
      });
      const ring = new T.Mesh(new T.RingGeometry(0.15, 0.22, 20), ringMat);
      ring.rotation.x = -Math.PI / 2;
      ring.position.y = 0.16;
      ring.visible = false;
      g.add(ring);
      ripples.push({ mesh: ring, mat: ringMat });
    }

    g.position.set(x, 0, z);
    super(name || `Jumping Fish Pond (${x.toFixed(1)},${z.toFixed(1)})`, g);

    this.t = rnd() * 4;
    this.fishMeshes = fishMeshes;
    this.ripples = ripples;
    this.rx = rx;
    this.rz = rz;
  }

  stepWorld(delta) {
    const dt = delta / 1000;
    this.t += dt;

    const cycleLen = 5.8;
    const swimFrac = 0.64;
    const jumpFrac = 0.13;

    this.fishMeshes.forEach((f, i) => {
      const t = this.t + f.phase;
      const u = (t % cycleLen) / cycleLen;
      f.yaw += Math.sin(t * 1.05 + i * 2) * 0.022 * dt;
      const lx = Math.sin(t * 0.55 + f.phase * 0.3) * (this.rx * 0.48);
      const lz = Math.cos(t * 0.43 + f.phase * 0.47) * (this.rz * 0.44);

      const swimY = -0.065 + Math.sin(t * 2.9 + i) * 0.018;
      if (u < swimFrac) {
        f.mesh.position.set(lx, swimY, lz);
      } else if (u < swimFrac + jumpFrac) {
        const v = (u - swimFrac) / jumpFrac;
        const arc = Math.sin(v * Math.PI);
        const hopY = arc * 0.58;
        const thrust = arc * 0.95;
        f.mesh.position.set(
          lx + Math.sin(f.yaw) * thrust,
          swimY + hopY,
          lz + Math.cos(f.yaw) * thrust,
        );
      } else {
        f.mesh.position.set(lx, swimY, lz);
      }
      f.mesh.rotation.y = f.yaw;
    });

    const splashBeg = swimFrac + jumpFrac;
    const splashDur = 0.42;
    this.ripples.forEach((ripple, i) => {
      const fish = this.fishMeshes[i];
      if (!fish) return;
      const tFish = this.t + fish.phase;
      const u = (tFish % cycleLen) / cycleLen;
      if (u >= splashBeg && u < splashBeg + splashDur) {
        const w = (u - splashBeg) / splashDur;
        ripple.mesh.visible = true;
        ripple.mesh.scale.set(1 + w * 6.2, 1 + w * 6.2, 1);
        ripple.mat.opacity = Math.max(0, 0.42 * (1 - w));
        ripple.mesh.position.set(
          fish.mesh.position.x,
          0.162,
          fish.mesh.position.z,
        );
      } else {
        ripple.mesh.visible = false;
        ripple.mesh.scale.setScalar(1);
        ripple.mat.opacity = 0;
      }
    });
  }
}
