// The one place that decides what a wheel turn, the side button and Back
// mean. It is pure: the store applies the returned state and the controller
// performs the returned command. Touch controls send the same events and
// commands, so both input paths share these rules.

export type HardwareEvent =
  | {readonly kind: 'wheel'; readonly steps: number}
  | {readonly kind: 'action' | 'action-long' | 'back'};

/** A transient layer above a route. Back closes the topmost one before it leaves the route. */
export type OverlayId = 'player-actions' | 'fullscreen' | 'disconnect-confirm' | 'auth-pairing';

export interface InputState {
  /** Open overlays, topmost last. */
  readonly overlays: readonly OverlayId[];
  /** What the route under the overlays gives the wheel to. */
  readonly surface: 'list' | 'player';
  readonly textFocused: boolean;
  /** Wheel seeking moves 1 second per detent instead of 5. */
  readonly preciseSeek: boolean;
}

export type Command =
  | {readonly type: 'none'}
  | {readonly type: 'move-focus'; readonly steps: number}
  | {readonly type: 'activate'}
  | {readonly type: 'seek'; readonly deltaMs: number}
  | {readonly type: 'toggle-playback'}
  | {readonly type: 'submit-text'}
  | {readonly type: 'blur-text'}
  | {readonly type: 'overlay-opened'; readonly id: OverlayId}
  | {readonly type: 'overlay-dismissed'; readonly id: OverlayId}
  | {readonly type: 'route-back'};

export const initialInputState: InputState = {
  overlays: [],
  surface: 'list',
  textFocused: false,
  preciseSeek: false,
};

const NONE: Command = {type: 'none'};

/**
 * Where input goes now. A focused text field owns it; otherwise the topmost
 * overlay's list does, unless that overlay is full screen; otherwise the route's own surface. Because this is
 * derived, closing an overlay hands input back to what had it before.
 */
export function inputTarget(state: InputState): 'text' | 'list' | 'player' {
  if (state.textFocused) return 'text';
  // Full screen is still the player: the wheel seeks and the side button plays.
  const top = state.overlays.at(-1);
  return top === undefined || top === 'fullscreen' ? state.surface : 'list';
}

export function openOverlay(state: InputState, id: OverlayId): InputState {
  return state.overlays.includes(id) ? state : {...state, overlays: [...state.overlays, id]};
}

export function dismissOverlay(state: InputState, id: OverlayId): InputState {
  return {...state, overlays: state.overlays.filter(open => open !== id)};
}

export function dispatchInput(
  state: InputState,
  event: HardwareEvent
): {readonly state: InputState; readonly command: Command} {
  const target = inputTarget(state);
  switch (event.kind) {
    case 'back': {
      if (state.textFocused) {
        return {state: {...state, textFocused: false}, command: {type: 'blur-text'}};
      }
      const top = state.overlays.at(-1);
      if (top !== undefined) {
        return {state: dismissOverlay(state, top), command: {type: 'overlay-dismissed', id: top}};
      }
      return {state, command: {type: 'route-back'}};
    }
    case 'wheel':
      if (target === 'text' || event.steps === 0) return {state, command: NONE};
      if (target === 'player') {
        const stepMs = state.preciseSeek ? 1000 : 5000;
        return {state, command: {type: 'seek', deltaMs: event.steps * stepMs}};
      }
      return {state, command: {type: 'move-focus', steps: event.steps}};
    case 'action':
      if (target === 'text') return {state, command: {type: 'submit-text'}};
      return {state, command: target === 'player' ? {type: 'toggle-playback'} : {type: 'activate'}};
    case 'action-long':
      if (target !== 'player') return {state, command: NONE};
      return {
        state: openOverlay(state, 'player-actions'),
        command: {type: 'overlay-opened', id: 'player-actions'},
      };
  }
}

/** The focused row after a wheel turn: it stops at both ends of the list. */
export function movedFocus(index: number, steps: number, count: number): number {
  return Math.max(0, Math.min(count - 1, index + steps));
}
