// "Now" for date headers and days-left labels, refreshed once a minute while
// Photos runs so "Today" turns into "Yesterday" at midnight.
import {create} from 'zustand';

export const useClock = create<{nowMs: number; tick: () => void}>()(set => ({
  nowMs: Date.now(),
  tick: () => set({nowMs: Date.now()}),
}));

/** Starts the minute tick; returns the stop function. */
export function startClock(): () => void {
  useClock.getState().tick();
  const timer = setInterval(() => useClock.getState().tick(), 60_000);
  return () => clearInterval(timer);
}
