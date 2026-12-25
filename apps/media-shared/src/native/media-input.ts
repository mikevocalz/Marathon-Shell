// The one module that reaches `MediaInput` (out/02-native.md section 6.4):
// named commands and wheel steps, never key codes. The board's native side
// owns the key mapping, including the R1 side key debounce.
import {sharedNativeObject} from './nitro';
import {HYBRID_KEYS} from './hybrid-keys';
import type {ListenerSubscription, Native} from './nitro';

export type MediaCommand = 'action' | 'action-long' | 'back' | 'focus' | 'shutter';

export interface MediaInput {
  readonly hasWheel: boolean;
  readonly hasShutterButton: boolean;
  /** Positive steps turn clockwise. Delivered only while this app is in front. */
  addOnWheelListener(onWheel: (steps: number) => void): ListenerSubscription;
  addOnCommandListener(onCommand: (command: MediaCommand) => void): ListenerSubscription;
}

export interface MediaInputHandlers {
  onCommand?: (command: MediaCommand) => void;
  onWheel?: (steps: number) => void;
}

export function mediaInput(): Native<MediaInput> {
  return sharedNativeObject<MediaInput>('media-input', HYBRID_KEYS.mediaInput);
}

/**
 * Subscribes the given handlers and returns one cleanup. On a host without
 * MediaInput it subscribes nothing: touch still works, and screens read
 * `hardwareHints()` before offering wheel or side-button copy.
 */
export function listenToMediaInput(handlers: MediaInputHandlers): () => void {
  const input = mediaInput();
  if (!input.available) return () => {};
  const subs: ListenerSubscription[] = [];
  if (handlers.onCommand) subs.push(input.object.addOnCommandListener(handlers.onCommand));
  if (handlers.onWheel) subs.push(input.object.addOnWheelListener(handlers.onWheel));
  return () => subs.forEach(sub => sub.remove());
}

/** What hardware this host reports, for hint copy only. */
export function hardwareHints(): {hasWheel: boolean; hasShutterButton: boolean} {
  const input = mediaInput();
  return input.available
    ? {hasWheel: input.object.hasWheel, hasShutterButton: input.object.hasShutterButton}
    : {hasWheel: false, hasShutterButton: false};
}
