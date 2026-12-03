const BUTTON = {
  a: 0, b: 1, brake: 6, throttle: 7, menu: 9,
  up: 12, down: 13, left: 14, right: 15,
};
const STEER_DEAD_ZONE = 0.18;
const TRIGGER_DEAD_ZONE = 0.05;
const MENU_DEAD_ZONE = 0.55;

function deadZone(value, threshold) {
  return Math.sign(value) * Math.max(0, (Math.abs(value) - threshold) / (1 - threshold));
}

export function createGamepadInput() {
  let previousIndex;
  let previousButtons = [];
  let previousDirection = null;
  let nextDirectionAt = 0;

  return (pads, now) => {
    const pad = Array.from(pads ?? []).find((candidate) =>
      candidate && candidate.connected !== false && candidate.mapping === 'standard');
    if (pad?.index !== previousIndex || !pad) {
      previousButtons = [];
      previousDirection = null;
    }
    previousIndex = pad?.index;
    const buttons = pad?.buttons ?? [];
    const held = (index) => Boolean(buttons[index]?.pressed);
    const pressed = (index) => held(index) && !previousButtons[index];
    const trigger = (index) => deadZone(buttons[index]?.value ?? Number(held(index)), TRIGGER_DEAD_ZONE);
    const dpadX = Number(held(BUTTON.right)) - Number(held(BUTTON.left));
    const dpadY = Number(held(BUTTON.down)) - Number(held(BUTTON.up));
    const [stickX = 0, stickY = 0] = pad?.axes ?? [];
    const menuX = Math.abs(stickX) >= MENU_DEAD_ZONE ? Math.sign(stickX) : 0;
    const menuY = Math.abs(stickY) >= MENU_DEAD_ZONE ? Math.sign(stickY) : 0;
    const x = dpadX || (!dpadY && menuX);
    const y = dpadY || (!dpadX && menuY);
    const vertical = y && (!x || Math.abs(stickY) > Math.abs(stickX));
    const direction = vertical ? (y < 0 ? 'up' : 'down') : x ? (x < 0 ? 'left' : 'right') : null;
    const navigate = direction && (direction !== previousDirection || now >= nextDirectionAt);
    if (navigate) nextDirectionAt = now + (direction === previousDirection ? 100 : 320);
    previousDirection = direction;

    const result = {
      connected: Boolean(pad),
      throttle: trigger(BUTTON.throttle),
      brake: trigger(BUTTON.brake),
      steer: dpadX || deadZone(stickX, STEER_DEAD_ZONE),
      jump: held(BUTTON.a),
      confirm: pressed(BUTTON.a),
      back: pressed(BUTTON.b),
      pause: pressed(BUTTON.menu),
      anyPressed: Array.from(buttons).some((_, index) => pressed(index)),
      direction: navigate ? direction : null,
    };
    previousButtons = Array.from(buttons, (button) => Boolean(button?.pressed));
    return result;
  };
}

export function mergeRideInput(keys, pad, jumpQueued) {
  const steer = Number(keys.right) - Number(keys.left);
  return {
    throttle: keys.throttle ? 1 : pad?.throttle ?? 0,
    brake: keys.brake ? 1 : pad?.brake ?? 0,
    steer: steer || (pad?.steer ?? 0),
    jump: Number(Boolean(keys.jump || pad?.jump || jumpQueued)),
  };
}
