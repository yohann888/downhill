import { writeFileSync } from 'node:fs';
import { createBike, stepBike, applyPickup, obstacleClearance } from '../src/physics/bike.js';
import { DT } from '../src/physics/constants.js';
import { createTerrain } from '../src/world/terrain.js';
import { createRandom, createValueNoise } from '../src/world/noise.js';
import { createObstacles, updateMovingObstacles } from '../src/world/obstacles.js';
import { createPickups } from '../src/world/pickups.js';
import { createRecorder, sampleGhost } from '../src/ghost.js';
import { ghostTimeAtZ, splitDelta } from '../src/splits.js';

const rows = [];
const row = (...values) => rows.push(values.map(value => typeof value === 'boolean' ? Number(value) : value ?? 'null').join('\t'));
for (const seed of [1, 7, 41, 0xffffffff]) {
  const random = createRandom(seed);
  row('random', seed, ...Array.from({ length: 20 }, random));
}
const noise = createValueNoise();
row('noise', -259.8, -0.1, noise(-259.8, -0.1));

const terrain = createTerrain();
const obstacles = createObstacles(terrain);
row('course', terrain.totalDrop, obstacles.length);
for (const checkpoint of terrain.checkpoints) row('checkpoint', checkpoint.x, checkpoint.z, checkpoint.heading);
for (const z of [21, 0, -6, -58, -80, -134.999, -135, -351, -705, -900, -933]) {
  for (const dx of [-34, -16, -3.1, 0, 2.1, 3.1, 9, 16, 19, 34]) {
    const x = terrain.centerX(z) + dx;
    const { crr, mu, outOfBounds } = terrain.surfaceAt(x, z);
    row('terrain', x, z, terrain.heightAt(x, z), crr, mu, outOfBounds, terrain.pathWeightAt(x, z));
  }
}
for (const time of [0, 2.1, 29.83]) {
  updateMovingObstacles(obstacles, time);
  row('move', time);
  for (const o of obstacles) {
    row('obstacle', o.type, o.x, o.z, o.r, o.h, o.rot, o.treeScale ?? 0, o.treeVariant ?? 0,
      o.foliageRadius ?? 0, o.hx ?? 0, o.hz ?? 0, o.x1 ?? 0, o.z1 ?? 0, o.x2 ?? 0, o.z2 ?? 0,
      o.walk?.amp ?? 0, o.walk?.speed ?? 0, o.walk?.phase ?? 0, o.baseX ?? 0, o.dir ?? 1,
      obstacleClearance(o, o.x + 1.2, o.z + 0.3));
  }
}
for (const p of createPickups(terrain, obstacles)) row('pickup', p.type, p.x, p.z, p.s, p.taken);

const fields = ['x', 'y', 'z', 'heading', 'v', 'vy', 'airborne', 'heavyLanding', 'landingImpact', 'steer',
  'brake', 'lean', 'slipping', 'slipTimer', 'aLat', 'aLatSigned', 'aLong', 'gripLimit', 'load', 'skid',
  'jumpCooldown', 'doubleJumpTime', 'doubleJumpUsed', 'doubleJumped', 'boostTime', 'boostTarget',
  'jumpBuffer', 'jumpHeld', 'groundedTimer', 'lastGroundY'];
const rock = obstacles.find(o => o.type === 'rock');
updateMovingObstacles(obstacles, 0);
const scenarios = [
  { z: -6, ticks: 1200, v: 0, obstacles: true, drive: i => [1, 0, i < 450 ? -0.21 : 0.17, i === 160 || i === 216] },
  { z: -112, ticks: 460, v: 18, drive: i => [1, i > 230 && i < 290 ? 0.35 : 0, 0, false] },
  { z: -6, ticks: 250, v: 12, drive: i => [0, i < 60 ? 1 : 0, 1, false] },
  { z: rock.z + 2, x: rock.x, heading: 0, ticks: 80, v: 13, obstacles: true, drive: () => [0, 0, 0, false] },
  { z: -6, ticks: 105, v: 5, drive: i => [1, 0, 0, i === 0 || i === 50] },
];
for (const scenario of scenarios) {
  const { z, v, ticks, drive } = scenario;
  const x = scenario.x ?? terrain.centerX(z);
  const heading = scenario.heading ?? Math.atan2(terrain.centerX(z - 0.5) - terrain.centerX(z + 0.5), 1);
  const b = createBike({ x, z, heading }, terrain);
  const recorder = createRecorder();
  const activeObstacles = scenario.obstacles ? obstacles : [];
  let time = 0;
  b.v = v;
  row('start', x, z, heading, v, Boolean(scenario.obstacles));
  for (let i = 0; i < ticks; i++) {
    const power = i === 0 ? 'energy' : i === 83 ? 'coffee' : '-';
    if (power !== '-') applyPickup(b, power);
    const [throttle, brake, steer, jump] = drive(i);
    updateMovingObstacles(activeObstacles, time);
    stepBike(b, { throttle, brake, steer, jump }, terrain, activeObstacles, DT);
    time += DT;
    recorder.sample(time, b);
    row('tick', throttle, brake, steer, jump, power, b.crashed?.replace(' ', '-') ?? '-', ...fields.map(key => b[key]));
  }
  const ghost = recorder.getGhost();
  row('frames', ghost.frames.length);
  for (const frame of ghost.frames) row('frame', ...frame);
  const pose = sampleGhost(ghost, 0.15);
  row('sample', 0.15, pose.x, pose.y, pose.z, pose.heading, pose.lean);
  row('split', z - 4, ghostTimeAtZ(ghost, z - 4));
}
row('delta', 34.23, 31.47, splitDelta(34.23, 31.47));

const text = rows.join('\n') + '\n';
if (process.argv[2]) writeFileSync(process.argv[2], text);
else process.stdout.write(text);
