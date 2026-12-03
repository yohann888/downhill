import { describe, expect, it } from 'vitest';
import {
  BRAKE_RAMP,
  CDA,
  CRR_TRAIL,
  DT,
  G,
  M,
  MU_TRAIL,
  PEDAL_POWER,
  RHO,
  STEER_MAX_LOW,
  WASHOUT_TIME,
  WHEELBASE,
} from '../src/physics/constants.js';
import { applyPickup, createBike, stepBike } from '../src/physics/bike.js';
import { airTimeBonus, heightBonus } from '../src/feel.js';
import {
  OTTER_DEPTH_RATIO,
  OTTER_HEIGHT_RATIO,
} from '../src/world/obstacles.js';
import { COFFEE_TIME, ENERGY_TIME } from '../src/world/pickups.js';
import { createTerrain } from '../src/world/terrain.js';
import { createPlaneTerrain, createStepDropTerrain } from './helpers.js';

const noInput = { throttle: 0, brake: 0, steer: 0 };
const wrapAngle = (angle) => Math.atan2(Math.sin(angle), Math.cos(angle));

function createHeightTerrain(heightAt) {
  return {
    heightAt,
    surfaceAt: () => ({ crr: CRR_TRAIL, mu: MU_TRAIL, outOfBounds: false }),
    centerX: () => 0,
    courseLength: 900,
    halfWidth: () => 100,
  };
}

describe('bike physics', () => {
  it('increases load in a sag and decreases it over a crest', () => {
    const sagTerrain = createHeightTerrain((_x, z) => 0.02 * (z + 50) ** 2);
    const sag = createBike({ x: 0, z: -50 }, sagTerrain);
    sag.v = 20;
    for (let elapsed = 0; elapsed < 0.375; elapsed += DT) {
      stepBike(sag, noInput, sagTerrain, [], DT);
    }
    expect(sag.load).toBeGreaterThan(1.15);

    const crestTerrain = createHeightTerrain((_x, z) => -0.02 * (z + 50) ** 2);
    const crest = createBike({ x: 0, z: -50 }, crestTerrain);
    crest.v = 8;
    for (let elapsed = 0; elapsed < 0.3; elapsed += DT) {
      stepBike(crest, noInput, crestTerrain, [], DT);
    }
    expect(crest.load).toBeLessThan(0.85);
  });

  it('allows full steering over a low-load crest without washing out', () => {
    const terrain = createHeightTerrain((_x, z) => -0.02 * (z + 50) ** 2);
    const bike = createBike({ x: 0, z: -50 }, terrain);
    bike.v = 15;

    for (let elapsed = 0; elapsed < 2; elapsed += DT) {
      stepBike(bike, { throttle: 1, brake: 0, steer: 1 }, terrain, [], DT);
    }

    expect(bike.crashed).not.toBe('washout');
  });

  it('keeps kicker height continuous across both trail edges', () => {
    const terrain = createTerrain();

    for (const kicker of terrain.kickers) {
      const z = -(kicker.s - 1);
      const center = terrain.centerX(z);
      const halfWidth = terrain.halfWidth(z);
      for (const side of [-1, 1]) {
        const inside = center + side * (halfWidth - 0.01);
        const outside = center + side * (halfWidth + 0.01);
        expect(
          Math.abs(terrain.heightAt(inside, z) - terrain.heightAt(outside, z)),
        ).toBeLessThan(0.1);
      }
    }
  });

  it('returns to trail center without washout or excessive kicker launch', () => {
    const terrain = createTerrain();
    const trailHeading = (z) =>
      Math.atan2(
        terrain.centerX(z - 0.5) - terrain.centerX(z + 0.5),
        1,
      );

    for (const s0 of [150, 260, 400, 650]) {
      for (const side of [-1, 1]) {
        for (const u0 of [3, 10]) {
          for (const v0 of [8, 14]) {
            const z0 = -s0;
            const bike = createBike({
              x: terrain.centerX(z0) +
                side * (terrain.halfWidth(z0) + u0),
              z: z0,
              heading: trailHeading(z0),
            }, terrain);
            bike.v = v0;
            let maxVy = 0;

            for (let elapsed = 0; elapsed < 3; elapsed += DT) {
              const d = bike.x - terrain.centerX(bike.z);
              const error = -d;
              const desired =
                trailHeading(bike.z) + Math.max(-0.6, Math.min(0.6, 0.12 * error));
              const steer = Math.max(
                -1,
                Math.min(1, 3 * wrapAngle(desired - bike.heading)),
              );
              stepBike(
                bike,
                { throttle: 1, brake: 0, steer },
                terrain,
                [],
                DT,
              );
              maxVy = Math.max(maxVy, bike.vy);
            }

            expect(bike.crashed).not.toBe('washout');
            expect(
              maxVy,
              `s0=${s0}, side=${side}, u0=${u0}, v0=${v0}`,
            ).toBeLessThanOrEqual(6);
          }
        }
      }
    }
  });

  it('lets steep camber steer the bike downhill without affecting gentle camber', () => {
    const steepTerrain = createHeightTerrain((x) => 0.8 * x);
    const steep = createBike({ x: 0, z: 0 }, steepTerrain);
    steep.v = 12;
    for (let elapsed = 0; elapsed < 1; elapsed += DT) {
      stepBike(steep, noInput, steepTerrain, [], DT);
    }
    expect(steep.heading).toBeLessThan(-0.01);
    expect(steep.crashed).toBeNull();

    const gentleTerrain = createHeightTerrain((x) => 0.2 * x);
    const gentle = createBike({ x: 0, z: 0 }, gentleTerrain);
    gentle.v = 12;
    for (let elapsed = 0; elapsed < 1; elapsed += DT) {
      stepBike(gentle, noInput, gentleTerrain, [], DT);
    }
    expect(Math.abs(gentle.heading)).toBeLessThan(0.01);
  });

  it('lets a right bank increase right-turn yaw and never washes out from camber alone', () => {
    const flatTerrain = createHeightTerrain(() => 0);
    const bankedTerrain = createHeightTerrain((x) => -0.3 * x);
    const flat = createBike({ x: 0, z: 0 }, flatTerrain);
    const banked = createBike({ x: 0, z: 0 }, bankedTerrain);
    const fullSteer = Math.atan((1.1 * MU_TRAIL * G * WHEELBASE) / 18 ** 2);
    flat.v = 18;
    banked.v = 18;
    flat.steer = fullSteer;
    banked.steer = fullSteer;
    stepBike(flat, { ...noInput, steer: 1 }, flatTerrain, [], DT);
    stepBike(banked, { ...noInput, steer: 1 }, bankedTerrain, [], DT);
    expect(flat.slipping).toBe(true);
    expect(banked.heading).toBeGreaterThan(flat.heading);

    const steepTerrain = createHeightTerrain((x) => 0.8 * x);
    const steep = createBike({ x: 0, z: 0 }, steepTerrain);
    steep.v = 15;
    for (let elapsed = 0; elapsed < 2; elapsed += DT) {
      stepBike(steep, noInput, steepTerrain, [], DT);
    }
    expect(steep.crashed).not.toBe('washout');
  });

  it('converges to analytic terminal velocity on a 30% grade', () => {
    const terrain = createPlaneTerrain(0.3);
    const bike = createBike({ x: 0, z: 0 }, terrain);
    const theta = Math.atan(0.3);
    const expected = Math.sqrt(
      (2 *
        M *
        G *
        (Math.sin(theta) - CRR_TRAIL * Math.cos(theta))) /
        (RHO * CDA),
    );

    for (let elapsed = 0; elapsed < 120; elapsed += DT) {
      stepBike(bike, noInput, terrain, [], DT);
    }

    console.log(`30% grade terminal velocity: ${bike.v.toFixed(2)} m/s`);
    expect(Math.abs(bike.v - expected) / expected).toBeLessThan(0.02);
  });

  it('scales pedal acceleration with a partial trigger press', () => {
    const terrain = createPlaneTerrain();
    const acceleration = (throttle) => {
      const bike = createBike({ x: 0, z: -50 }, terrain);
      bike.v = 5;
      stepBike(bike, { ...noInput, throttle }, terrain, [], DT);
      return bike.aLong;
    };

    const coasting = acceleration(0);
    const fullPedal = acceleration(1) - coasting;
    expect(fullPedal).toBeGreaterThan(0);
    expect(acceleration(0.25) - coasting).toBeCloseTo(fullPedal * 0.25, 10);
    expect(acceleration(0.75) - coasting).toBeCloseTo(fullPedal * 0.75, 10);
  });

  it('reaches pedal-power-limited speed on flat ground', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    const rollingForce = CRR_TRAIL * M * G;
    const quadraticDrag = 0.5 * RHO * CDA;
    let low = 0;
    let high = 100;
    for (let iteration = 0; iteration < 80; iteration += 1) {
      const middle = (low + high) / 2;
      if (PEDAL_POWER / middle > rollingForce + quadraticDrag * middle ** 2) {
        low = middle;
      } else {
        high = middle;
      }
    }
    const expected = (low + high) / 2;
    const throttle = { throttle: 1, brake: 0, steer: 0 };

    for (let elapsed = 0; elapsed < 60; elapsed += DT) {
      stepBike(bike, throttle, terrain, [], DT);
    }

    console.log(`pedal top speed: ${bike.v.toFixed(2)} m/s`);
    expect(Math.abs(bike.v - expected) / expected).toBeLessThan(0.03);
  });

  it('ramps braking, stops without reversing, and matches an independent stopping integrator', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = 15;
    const grip = MU_TRAIL * G;
    const tinyDt = 1e-5;
    let expectedSpeed = 15;
    let expectedBrake = 0;
    let expectedDistance = 0;
    while (expectedSpeed > 0) {
      expectedBrake = Math.min(1, expectedBrake + tinyDt / BRAKE_RAMP);
      const drag = (0.5 * RHO * CDA * expectedSpeed ** 2) / M;
      const acceleration =
        -CRR_TRAIL * G - drag - expectedBrake * grip;
      expectedSpeed = Math.max(0, expectedSpeed + acceleration * tinyDt);
      expectedDistance += expectedSpeed * tinyDt;
    }

    const brake = { throttle: 0, brake: 1, steer: 0 };
    let previousZ = bike.z;
    let steps = 0;
    while (bike.v > 0 && steps < 120 * 5) {
      stepBike(bike, brake, terrain, [], DT);
      expect(bike.v).toBeGreaterThanOrEqual(0);
      expect(bike.z).toBeLessThanOrEqual(previousZ);
      previousZ = bike.z;
      steps += 1;
    }

    const stoppingDistance = -bike.z;
    console.log(`braking distance: ${stoppingDistance.toFixed(2)} m`);
    expect(bike.v).toBe(0);
    expect(Math.abs(stoppingDistance - expectedDistance) / expectedDistance).toBeLessThan(
      0.05,
    );
  });

  it('reports skid under hard braking, but not while coasting or airborne', () => {
    const terrain = createPlaneTerrain();
    const braking = createBike({ x: 0, z: 0 }, terrain);
    braking.v = 15;
    const brake = { throttle: 0, brake: 1, steer: 0 };
    for (let elapsed = 0; elapsed < 0.4; elapsed += DT) {
      stepBike(braking, brake, terrain, [], DT);
    }
    expect(braking.skid).toBeGreaterThan(0.5);

    const coasting = createBike({ x: 0, z: 0 }, terrain);
    coasting.v = 15;
    stepBike(coasting, noInput, terrain, [], DT);
    expect(coasting.skid).toBeCloseTo(0);

    const airborne = createBike({ x: 0, z: 0 }, terrain);
    airborne.v = 15;
    airborne.airborne = true;
    stepBike(airborne, brake, terrain, [], DT);
    expect(airborne.skid).toBe(0);
  });

  it('hops about 1.03 m, observes cooldown, and stays below the air-bonus thresholds', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    const jump = { ...noInput, jump: 1 };
    stepBike(bike, jump, terrain, [], DT);
    expect(bike.airborne).toBe(true);
    expect(bike.jumpCooldown).toBeCloseTo(0.4);

    let maxHeight = bike.y;
    let airtime = 0;
    for (let elapsed = 0; elapsed < 1 && bike.airborne; elapsed += DT) {
      stepBike(bike, noInput, terrain, [], DT);
      airtime += DT;
      maxHeight = Math.max(maxHeight, bike.y);
    }

    expect(maxHeight).toBeCloseTo(1.03, 1);
    expect(airtime).toBeCloseTo(0.92, 1);
    expect(airTimeBonus(airtime)).toBe(0);
    expect(heightBonus(maxHeight)).toBe(0);

    const cooldownBike = createBike({ x: 0, z: 0 }, terrain);
    stepBike(cooldownBike, jump, terrain, [], DT);
    cooldownBike.airborne = false;
    cooldownBike.y = terrain.heightAt(cooldownBike.x, cooldownBike.z);
    cooldownBike.vy = 0;
    const cooldown = cooldownBike.jumpCooldown;
    stepBike(cooldownBike, jump, terrain, [], DT);
    expect(cooldownBike.jumpCooldown).toBeLessThan(cooldown);
    expect(cooldownBike.jumpCooldown).toBeGreaterThan(0);
    expect(cooldownBike.airborne).toBe(false);
  });

  it('turns toward positive x at low speed with the expected yaw rate', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = 3;
    const steer = { throttle: 0, brake: 0, steer: 1 };
    let previousHeading = bike.heading;
    for (let elapsed = 0; elapsed < 1; elapsed += DT) {
      bike.v = 3;
      previousHeading = bike.heading;
      stepBike(bike, steer, terrain, [], DT);
    }
    const deltaMax = Math.min(
      STEER_MAX_LOW,
      Math.atan((1.1 * MU_TRAIL * G * WHEELBASE) / 9),
    );
    const expectedYawRate = (3 * Math.tan(deltaMax)) / WHEELBASE;
    const yawRate = (bike.heading - previousHeading) / DT;

    expect(bike.heading).toBeGreaterThan(0);
    expect(Math.abs(yawRate - expectedYawRate) / expectedYawRate).toBeLessThan(
      0.03,
    );
  });

  it('limits lateral acceleration during high-speed cornering without washout', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = 18;
    const steer = { throttle: 0, brake: 0, steer: 1 };

    for (let elapsed = 0; elapsed < 3; elapsed += DT) {
      stepBike(bike, steer, terrain, [], DT);
    }

    expect(bike.crashed).toBeNull();
    expect(bike.slipping).toBe(true);
    expect(Math.abs(bike.aLat)).toBeLessThanOrEqual(MU_TRAIL * G + 1e-6);
  });

  it('washes out under high-speed steering and braking, but not at low speed', () => {
    const terrain = createPlaneTerrain();
    const highSpeed = createBike({ x: 0, z: 0 }, terrain);
    highSpeed.v = 18;
    const hardCorner = { throttle: 0, brake: 1, steer: 1 };
    let elapsed = 0;
    while (!highSpeed.crashed && elapsed < 1) {
      stepBike(highSpeed, hardCorner, terrain, [], DT);
      elapsed += DT;
    }
    expect(highSpeed.crashed).toBe('washout');
    expect(elapsed).toBeLessThan(1);
    expect(highSpeed.slipTimer).toBeGreaterThan(WASHOUT_TIME);

    const lowSpeed = createBike({ x: 0, z: 0 }, terrain);
    lowSpeed.v = 4;
    for (let time = 0; time < 3; time += DT) {
      stepBike(lowSpeed, hardCorner, terrain, [], DT);
    }
    expect(lowSpeed.crashed).not.toBe('washout');
  });

  it('lands from step drops without crashing', () => {
    for (const { drop, expectedCrash } of [
      { drop: 1.5, expectedCrash: null },
      { drop: 18, expectedCrash: null },
    ]) {
      const terrain = createStepDropTerrain(drop);
      const bike = createBike({ x: 0, z: 0 }, terrain);
      bike.v = 12;
      let wasAirborne = false;
      for (let elapsed = 0; elapsed < 4 && !bike.crashed; elapsed += DT) {
        stepBike(bike, noInput, terrain, [], DT);
        wasAirborne ||= bike.airborne;
      }
      expect(wasAirborne).toBe(true);
      expect(bike.airborne).toBe(false);
      expect(bike.crashed).toBe(expectedCrash);
      if (drop === 1.5) {
        expect(bike.airborne).toBe(false);
      }
    }
  });

  it('keeps speed through a medium-hard 4m flat landing without crashing', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.y += 4;
    bike.airborne = true;
    bike.v = 10;
    let speedBeforeLanding = bike.v;
    for (let elapsed = 0; elapsed < 5 && bike.airborne; elapsed += DT) {
      speedBeforeLanding = bike.v;
      stepBike(bike, noInput, terrain, [], DT);
    }

    expect(bike.airborne).toBe(false);
    expect(bike.crashed).toBeNull();
    expect(bike.heavyLanding).toBe(true);
    expect(bike.landingImpact).toBeCloseTo(Math.sqrt(2 * G * 4), 0);
    expect(bike.v).toBeGreaterThan(speedBeforeLanding * 0.99);
    expect(bike.v).toBeGreaterThan(9.5);

    stepBike(bike, noInput, createPlaneTerrain(), [], DT);
    expect(bike.heavyLanding).toBe(false);
    expect(bike.landingImpact).toBe(0);
  });

  it('lands from 17m and 30m falls without crashing or losing horizontal speed', () => {
    for (const height of [17, 30]) {
      const terrain = createPlaneTerrain();
      const bike = createBike({ x: 0, z: 0 }, terrain);
      bike.y += height;
      bike.airborne = true;
      bike.v = 10;
      let speedBeforeLanding = bike.v;
      for (let elapsed = 0; elapsed < 5 && bike.airborne; elapsed += DT) {
        speedBeforeLanding = bike.v;
        stepBike(bike, noInput, terrain, [], DT);
      }

      expect(bike.airborne).toBe(false);
      expect(bike.crashed).toBeNull();
      expect(bike.heavyLanding).toBe(true);
      expect(bike.v).toBeGreaterThan(speedBeforeLanding * 0.99);
    }
  });

  it('does not scrub speed landing onto a 0.3 downslope at 18m/s', () => {
    const terrain = createPlaneTerrain(0.3);
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.y += 0.02;
    bike.airborne = true;
    bike.v = 18;
    bike.vy = -Math.sqrt(2 * G * 4);
    stepBike(bike, noInput, terrain, [], DT);

    expect(bike.airborne).toBe(false);
    expect(bike.crashed).toBeNull();
    expect(bike.heavyLanding).toBe(false);
    expect(bike.v).toBeGreaterThan(18 * 0.85);
  });

  it('crashes at speed on a rock, pushes a slow bike clear, and can jump a log', () => {
    const terrain = createPlaneTerrain();
    const rock = { type: 'rock', x: 0, z: -1, r: 1.05, h: 0.9, rot: 0 };
    const fast = createBike({ x: 0, z: 0 }, terrain);
    fast.v = 8;
    for (let elapsed = 0; elapsed < 1 && !fast.crashed; elapsed += DT) {
      stepBike(fast, noInput, terrain, [rock], DT);
    }
    expect(fast.crashed).toBe('rock');

    const slow = createBike({ x: 0, z: 0 }, terrain);
    slow.v = 2;
    for (let elapsed = 0; elapsed < 2; elapsed += DT) {
      stepBike(slow, noInput, terrain, [rock], DT);
    }
    expect(slow.crashed).toBeNull();
    expect(slow.v).toBe(0);
    expect(Math.hypot(slow.x - rock.x, slow.z - rock.z)).toBeGreaterThanOrEqual(
      slow.v + 0.35 + rock.r - 1e-9,
    );

    const log = {
      type: 'log',
      x: 0,
      z: -0.3,
      x1: -1,
      z1: -0.3,
      x2: 1,
      z2: -0.3,
      r: 0.2,
      h: 0.4,
      rot: 0,
    };
    const jumper = createBike({ x: 0, z: 0 }, terrain);
    jumper.v = 8;
    jumper.y += 1;
    jumper.airborne = true;
    for (let elapsed = 0; elapsed < 0.1; elapsed += DT) {
      stepBike(jumper, noInput, terrain, [log], DT);
    }
    expect(jumper.crashed).toBeNull();
  });

  it('crashes into a tree trunk but only bursts foliage once outside the trunk', () => {
    const terrain = createPlaneTerrain();
    const tree = {
      type: 'tree',
      x: 0,
      z: -1,
      r: 0.32,
      foliageRadius: 1.6,
      h: 10,
    };
    const trunkHit = createBike({ x: 0, z: 0 }, terrain);
    trunkHit.v = 8;
    for (let elapsed = 0; elapsed < 1 && !trunkHit.crashed; elapsed += DT) {
      stepBike(trunkHit, noInput, terrain, [tree], DT);
    }
    expect(trunkHit.crashed).toBe('tree');

    const foliageBike = createBike({ x: 0.9, z: 0 }, terrain);
    foliageBike.v = 8;
    const baseline = createBike({ x: 0.9, z: 0 }, terrain);
    baseline.v = 8;
    let foliageBursts = 0;
    for (let elapsed = 0; elapsed < 2; elapsed += DT) {
      stepBike(foliageBike, noInput, terrain, [tree], DT);
      stepBike(baseline, noInput, terrain, [], DT);
      if (foliageBike.foliageHit) foliageBursts += 1;
    }
    expect(foliageBike.crashed).toBeNull();
    expect(foliageBursts).toBe(1);
    expect(foliageBike.v).toBeCloseTo(baseline.v, 8);
  });

  it('passes above an otter but Ottifies on contact below its visible height', () => {
    const terrain = createPlaneTerrain();
    const rock = {
      type: 'rock',
      x: 0,
      z: -1,
      r: 1.05,
      hx: 1.05,
      hz: 1.05 * OTTER_DEPTH_RATIO,
      h: 0.9,
    };
    const bikeAtClearance = (clearance) => {
      const bike = createBike({ x: 0, z: 0 }, terrain);
      bike.v = 8;
      bike.y += clearance;
      bike.airborne = true;
      for (let elapsed = 0; elapsed < 1 && !bike.crashed; elapsed += DT) {
        stepBike(bike, noInput, terrain, [rock], DT);
      }
      return bike;
    };
    expect(bikeAtClearance(1.5).crashed).toBeNull();
    expect(bikeAtClearance(0.4).crashed).toBe('rock');
  });

  it('uses the otter footprint ellipse for up-trail and side collisions', () => {
    const terrain = createPlaneTerrain();
    const otter = {
      type: 'rock',
      x: 0,
      z: 0,
      r: 1,
      hx: 1,
      hz: OTTER_DEPTH_RATIO,
      h: 10,
    };
    const bikeAt = (x, z) => {
      const bike = createBike({ x, z }, terrain);
      bike.v = 8;
      stepBike(bike, noInput, terrain, [otter], DT);
      return bike;
    };

    expect(bikeAt(0, 1).crashed).toBeNull();
    expect(bikeAt(0, 0.6).crashed).toBe('rock');
    expect(bikeAt(1.2, 0).crashed).toBe('rock');
    expect(bikeAt(1.5, 0).crashed).toBeNull();
  });

  it('does not let a flat-ground hop clear the smallest otter', () => {
    const terrain = createPlaneTerrain();
    const otter = {
      type: 'rock',
      x: 0,
      z: -2.5,
      r: 0.6,
      hx: 0.6,
      hz: 0.6 * OTTER_DEPTH_RATIO,
      h: OTTER_HEIGHT_RATIO * 2 * 0.6,
    };
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = 10;
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [otter], DT);
    for (let elapsed = 0; elapsed < 1 && !bike.crashed; elapsed += DT) {
      stepBike(bike, noInput, terrain, [otter], DT);
    }
    expect(bike.crashed).toBe('rock');
    expect(otter.h).toBeGreaterThan(0.62);
  });

  it('clears a log with a flat-ground hop at speed', () => {
    const terrain = createPlaneTerrain();
    const log = {
      type: 'log',
      x: 0,
      z: -2.5,
      x1: -1,
      z1: -2.5,
      x2: 1,
      z2: -2.5,
      r: 0.2,
      h: 0.4,
    };
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = 10;
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [log], DT);
    for (let elapsed = DT; elapsed < 1 && !bike.crashed; elapsed += DT) {
      stepBike(bike, noInput, terrain, [log], DT);
    }
    expect(bike.crashed).toBeNull();
  });

  it.each([6, 15])('clears a 0.4 m log at %s m/s with a timed hop', (speed) => {
    const terrain = createPlaneTerrain();
    const logZ = -speed * 0.45;
    const log = {
      type: 'log',
      x: 0,
      z: logZ,
      x1: -1,
      z1: logZ,
      x2: 1,
      z2: logZ,
      r: 0.2,
      h: 0.4,
    };
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = speed;
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [log], DT);
    for (let elapsed = DT; elapsed < 1.2 && bike.z > logZ - 0.8 && !bike.crashed; elapsed += DT) {
      stepBike(bike, noInput, terrain, [log], DT);
    }
    expect(bike.crashed).toBeNull();
    expect(bike.z).toBeLessThan(logZ - 0.8);
  });

  it('buffers a jump pressed 0.1 seconds before touchdown', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [], DT);
    for (let elapsed = DT; elapsed < 0.8; elapsed += DT) {
      stepBike(bike, noInput, terrain, [], DT);
    }
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [], DT);
    stepBike(bike, noInput, terrain, [], DT);
    for (let elapsed = 0; bike.airborne && elapsed < 0.2; elapsed += DT) {
      stepBike(bike, noInput, terrain, [], DT);
    }
    expect(bike.airborne).toBe(false);
    stepBike(bike, noInput, terrain, [], DT);
    expect(bike.airborne).toBe(true);
    expect(bike.jumpCooldown).toBeCloseTo(0.4);
  });

  it('does not repeat a hop while jump remains held', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    for (let elapsed = 0; elapsed < 2; elapsed += DT) {
      stepBike(bike, { ...noInput, jump: 1 }, terrain, [], DT);
    }
    expect(bike.airborne).toBe(false);
    expect(bike.jumpCooldown).toBe(0);
  });

  it('allows a coyote hop briefly after leaving a bump', () => {
    const terrain = createStepDropTerrain(1);
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = 12;
    for (let elapsed = 0; elapsed < 4 && !bike.airborne; elapsed += DT) {
      stepBike(bike, noInput, terrain, [], DT);
    }
    expect(bike.airborne).toBe(true);
    expect(bike.groundedTimer).toBeGreaterThan(0);
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [], DT);
    expect(bike.jumpCooldown).toBeCloseTo(0.4);
    expect(bike.vy).toBeGreaterThan(0);
  });
});

describe('hop on a downhill', () => {
  it('keeps the same short airtime at speed on a steep slope', () => {
    const terrain = createPlaneTerrain(0.3);
    const bike = createBike({ x: 0, z: 0 }, terrain);
    bike.v = 25;
    for (let i = 0; i < 240 && (bike.airborne || i < 12); i += 1) {
      stepBike(bike, noInput, terrain, [], DT);
    }
    expect(bike.airborne).toBe(false);
    expect(bike.v).toBeGreaterThan(15);
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [], DT);
    let air = DT;
    while (bike.airborne && air < 3) {
      stepBike(bike, noInput, terrain, [], DT);
      air += DT;
    }
    expect(bike.crashed).toBeFalsy();
    expect(air).toBeGreaterThan(0.25);
    expect(air).toBeLessThan(1);
    expect(airTimeBonus(air)).toBe(0);
  });
});

describe('power-up physics', () => {
  it('clamps the coffee boost target and accelerates only for its timer', () => {
    const terrain = createPlaneTerrain();
    const targetBike = createBike({ x: 0, z: 0 }, terrain);
    applyPickup(targetBike, 'coffee');
    expect(targetBike.boostTarget).toBe(16);
    targetBike.v = 10;
    applyPickup(targetBike, 'coffee');
    expect(targetBike.boostTime).toBe(COFFEE_TIME);
    expect(targetBike.boostTarget).toBe(20);
    targetBike.v = 30;
    applyPickup(targetBike, 'coffee');
    expect(targetBike.boostTarget).toBe(36);

    const boosted = createBike({ x: 0, z: 0 }, terrain);
    const baseline = createBike({ x: 0, z: 0 }, terrain);
    boosted.v = 8;
    baseline.v = 8;
    applyPickup(boosted, 'coffee');
    for (let step = 0; step < COFFEE_TIME / DT; step += 1) {
      stepBike(boosted, noInput, terrain, [], DT);
      stepBike(baseline, noInput, terrain, [], DT);
    }
    expect(boosted.v).toBeGreaterThan(baseline.v);
    expect(boosted.boostTime).toBe(0);

    const comparison = createBike({ x: boosted.x, z: boosted.z }, terrain);
    comparison.v = boosted.v;
    stepBike(boosted, noInput, terrain, [], DT);
    stepBike(comparison, noInput, terrain, [], DT);
    expect(boosted.v).toBeCloseTo(comparison.v, 10);
  });

  it('lets braking override coffee boost on a steep downhill', () => {
    const terrain = createPlaneTerrain(0.35);
    const boosted = createBike({ x: 0, z: 0 }, terrain);
    const unboosted = createBike({ x: 0, z: 0 }, terrain);
    boosted.v = 18;
    unboosted.v = 18;
    applyPickup(boosted, 'coffee');
    const brake = { throttle: 0, brake: 1, steer: 0 };

    for (let elapsed = 0; elapsed < 1; elapsed += DT) {
      stepBike(boosted, brake, terrain, [], DT);
      stepBike(unboosted, brake, terrain, [], DT);
    }

    expect(boosted.v).toBeLessThan(18);
    expect(Math.abs(boosted.v - unboosted.v)).toBeLessThanOrEqual(0.1);
  });

  it('allows one double jump per air only while the energy timer is active', () => {
    const terrain = createPlaneTerrain();
    const unpowered = createBike({ x: 0, z: 0 }, terrain);
    unpowered.airborne = true;
    unpowered.y = 2;
    stepBike(unpowered, { ...noInput, jump: 1 }, terrain, [], DT);
    expect(unpowered.doubleJumped).toBe(false);

    const powered = createBike({ x: 0, z: 0 }, terrain);
    powered.airborne = true;
    powered.y = 2;
    applyPickup(powered, 'energy');
    expect(powered.doubleJumpTime).toBe(ENERGY_TIME);
    stepBike(powered, { ...noInput, jump: 1 }, terrain, [], DT);
    expect(powered.doubleJumpUsed).toBe(true);
    expect(powered.doubleJumped).toBe(true);
    const vyBeforeSecondPress = powered.vy;
    powered.jumpCooldown = 0;
    stepBike(powered, { ...noInput, jump: 1 }, terrain, [], DT);
    expect(powered.vy).toBeCloseTo(vyBeforeSecondPress - G * DT, 10);
  });

  it('does not double-fire from a ground hop and resets use state on landing', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    applyPickup(bike, 'energy');
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [], DT);
    expect(bike.doubleJumped).toBe(false);
    expect(bike.doubleJumpUsed).toBe(false);
    expect(bike.vy).toBeCloseTo(4.5 - G * DT, 10);

    bike.y = 0.005;
    bike.vy = -1;
    bike.airborne = true;
    bike.doubleJumpUsed = true;
    bike.doubleJumped = true;
    stepBike(bike, noInput, terrain, [], DT);
    expect(bike.airborne).toBe(false);
    expect(bike.doubleJumpUsed).toBe(false);
    expect(bike.doubleJumped).toBe(false);
  });

  it('expires energy after 30 seconds and clears coffee on crash', () => {
    const terrain = createPlaneTerrain();
    const bike = createBike({ x: 0, z: 0 }, terrain);
    applyPickup(bike, 'energy');
    for (let step = 0; step < ENERGY_TIME / DT; step += 1) {
      stepBike(bike, noInput, terrain, [], DT);
    }
    expect(bike.doubleJumpTime).toBe(0);
    bike.airborne = true;
    bike.y = 2;
    stepBike(bike, { ...noInput, jump: 1 }, terrain, [], DT);
    expect(bike.doubleJumped).toBe(false);

    applyPickup(bike, 'coffee');
    applyPickup(bike, 'energy');
    bike.crashed = 'rock';
    stepBike(bike, noInput, terrain, [], DT);
    expect(bike.boostTime).toBe(0);
    expect(bike.doubleJumpTime).toBeCloseTo(ENERGY_TIME - DT, 10);
  });
});
