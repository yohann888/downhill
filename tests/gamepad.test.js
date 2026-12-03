import { describe, expect, it } from 'vitest';
import { createGamepadInput, mergeRideInput } from '../src/gamepad.js';

function pad({ axes = [0, 0], down = [], triggers = [0, 0], mapping = 'standard', connected = true } = {}) {
  return {
    index: 0, mapping, connected, axes,
    buttons: Array.from({ length: 16 }, (_, index) => ({
      pressed: down.includes(index),
      value: index === 6 ? triggers[0] : index === 7 ? triggers[1] : Number(down.includes(index)),
    })),
  };
}

describe('Xbox standard gamepad', () => {
  it('scales steering and triggers outside their dead zones and prioritizes the D-pad', () => {
    const poll = createGamepadInput();
    expect(poll([pad({ axes: [0.12, 0], triggers: [0.04, 0.05] })], 0))
      .toMatchObject({ steer: 0, throttle: 0, brake: 0, direction: null });
    const analog = poll([pad({ axes: [0.59, 0], triggers: [0.525, 1] })], 16);
    expect(analog.steer).toBeCloseTo(0.5);
    expect(analog.brake).toBeCloseTo(0.5);
    expect(analog.throttle).toBe(1);
    expect(poll([pad({ axes: [1, 0], down: [14] })], 32)).toMatchObject({ steer: -1, direction: 'left' });
  });

  it('keeps A held for riding but only emits fresh A, B and Menu presses', () => {
    const poll = createGamepadInput();
    const pressed = pad({ down: [0, 1, 9] });
    expect(poll([pressed], 0)).toMatchObject({ jump: true, confirm: true, back: true, pause: true, anyPressed: true });
    expect(poll([pressed], 16)).toMatchObject({ jump: true, confirm: false, back: false, pause: false, anyPressed: false });
    expect(poll([pad()], 32)).toMatchObject({ jump: false });
    expect(poll([pressed], 48).confirm).toBe(true);
  });

  it('repeats directional input after a delay and emits changed directions immediately', () => {
    const poll = createGamepadInput();
    const up = pad({ axes: [0, -1] });
    expect(poll([up], 0).direction).toBe('up');
    expect(poll([up], 319).direction).toBeNull();
    expect(poll([up], 320).direction).toBe('up');
    expect(poll([up], 419).direction).toBeNull();
    expect(poll([pad({ down: [13] })], 420).direction).toBe('down');
  });

  it('ignores nonstandard and disconnected devices and clears held input when the pad disappears', () => {
    const poll = createGamepadInput();
    expect(poll([null, pad({ mapping: '' }), pad({ connected: false })], 0).connected).toBe(false);
    expect(poll([pad({ down: [0] })], 16).jump).toBe(true);
    expect(poll([], 32)).toMatchObject({ connected: false, jump: false, throttle: 0, steer: 0 });
    expect(poll([pad({ down: [0] })], 48).confirm).toBe(true);
  });

  it('preserves digital keyboard/touch controls and queued jumps alongside analog input', () => {
    const keys = { left: false, right: false, throttle: false, brake: false, jump: false };
    const controller = { steer: -0.5, throttle: 0.6, brake: 0.4, jump: false };
    expect(mergeRideInput(keys, controller, true)).toEqual({ steer: -0.5, throttle: 0.6, brake: 0.4, jump: 1 });
    expect(mergeRideInput({ ...keys, right: true, brake: true }, controller, false))
      .toEqual({ steer: 1, throttle: 0.6, brake: 1, jump: 0 });
    expect(mergeRideInput({ ...keys, throttle: true, jump: true }, null, false))
      .toEqual({ steer: 0, throttle: 1, brake: 0, jump: 1 });
  });
});
