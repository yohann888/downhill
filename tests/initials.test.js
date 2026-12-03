import { describe, expect, it } from 'vitest';
import { stepInitialValue } from '../src/initials.js';

describe('initials picker', () => {
  it('cycles through blank in either direction so a slot can be cleared', () => {
    expect(stepInitialValue('A', -1)).toBe('');
    expect(stepInitialValue('9', 1)).toBe('');
    expect(stepInitialValue('', 1)).toBe('A');
    expect(stepInitialValue('', -1)).toBe('9');
  });

  it('retains the existing letter and number order', () => {
    expect(stepInitialValue('Z', 1)).toBe('0');
    expect(stepInitialValue('0', -1)).toBe('Z');
  });
});
