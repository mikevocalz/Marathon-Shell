// The self-timer: the setting (kept in memory; Settings says it resets when
// Camera closes, since there is no settings storage on QNX yet) and the
// countdown in progress.
import {create} from 'zustand';

export const TIMER_CHOICES = [0, 3, 10, 15] as const;
export type TimerSeconds = (typeof TIMER_CHOICES)[number];

interface TimerStore {
  seconds: TimerSeconds;
  /** Seconds left while counting down. */
  left?: number;
  setSeconds: (seconds: TimerSeconds) => void;
  /** Counts down, then calls `fire`. Returns false when the timer is off. */
  start: (fire: () => void) => boolean;
  cancel: () => void;
}

let tick: ReturnType<typeof setInterval> | undefined;

export const useTimer = create<TimerStore>()((set, get) => ({
  seconds: 0,
  left: undefined,
  setSeconds: seconds => set({seconds}),
  start: fire => {
    const {seconds} = get();
    if (seconds === 0) return false;
    get().cancel();
    set({left: seconds});
    tick = setInterval(() => {
      const left = (get().left ?? 1) - 1;
      if (left > 0) return set({left});
      get().cancel();
      fire();
    }, 1000);
    return true;
  },
  cancel: () => {
    if (tick !== undefined) clearInterval(tick);
    tick = undefined;
    set({left: undefined});
  },
}));
