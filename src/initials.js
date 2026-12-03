export const INITIALS_CHARS = [...'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789', ''];

export function stepInitialValue(value, amount) {
  const index = INITIALS_CHARS.indexOf(value);
  return INITIALS_CHARS[(index + amount + INITIALS_CHARS.length) % INITIALS_CHARS.length];
}
