import {create} from 'zustand';
import {dismissOverlay, dispatchInput, initialInputState, openOverlay} from '../input/dispatcher';
import type {Command, HardwareEvent, InputState, OverlayId} from '../input/dispatcher';
import type {UnavailableReason} from '../native/nitro';

interface InputStore extends InputState {
  /** The focused row of each list, by list key. Kept after the list unmounts so Back returns to the same row. */
  readonly focusedRow: Readonly<Record<string, number>>;
  /** Whether the native wheel and button adapter is delivering events. */
  readonly hardware: 'connected' | UnavailableReason;
  dispatch(event: HardwareEvent): Command;
  open(id: OverlayId): void;
  dismiss(id: OverlayId): void;
  setSurface(surface: InputState['surface']): void;
  setTextFocused(focused: boolean): void;
  setPreciseSeek(precise: boolean): void;
  focusRow(list: string, index: number): void;
}

export const useInputStore = create<InputStore>()((set, get) => ({
  ...initialInputState,
  focusedRow: {},
  hardware: 'nitro-not-installed',
  dispatch(event) {
    const {state, command} = dispatchInput(get(), event);
    set(state);
    return command;
  },
  open: id => set(state => openOverlay(state, id)),
  dismiss: id => set(state => dismissOverlay(state, id)),
  setSurface: surface => set({surface}),
  setTextFocused: textFocused => set({textFocused}),
  setPreciseSeek: preciseSeek => set({preciseSeek}),
  focusRow: (list, index) => set(state => ({focusedRow: {...state.focusedRow, [list]: index}})),
}));
