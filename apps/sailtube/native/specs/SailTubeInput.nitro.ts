import { HybridObject } from 'nitro-core';

/**
 * The Rabbit R1's wheel, side button and Back, translated once by the native
 * input adapter. JS never sees raw key codes.
 */
export declare class SailTubeInput extends HybridObject {
  /**
   * `kind` is `wheel`, `action`, `action-long` or `back`. `steps` is the signed
   * number of wheel detents (positive is away from the user) and 0 for the
   * other kinds. `action-long` is sent only by hardware that reports a long
   * press as its own event. Returns an id for {@linkcode removeListener}.
   */
  addOnInputListener(listener: (kind: string, steps: number) => void): number;
  /** Idempotent. */
  removeListener(id: number): void;
}
