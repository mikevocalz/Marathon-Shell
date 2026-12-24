import {create} from 'zustand';
import type {UnavailableReason} from '../native/nitro';
import type {PlaybackSnapshot} from '../native/playback';

/** The playback backend as the UI needs it. `idle` means nothing has asked for playback yet. */
export type PlaybackBackend =
  | {readonly status: 'idle'}
  | {readonly status: 'unavailable'; readonly reason: UnavailableReason}
  | {readonly status: 'ready'; readonly canSeek: boolean};

interface PlayerStore {
  readonly backend: PlaybackBackend;
  /** The media id last sent to the session, or `undefined` before the first one. */
  readonly mediaId: string | undefined;
  /** The latest coalesced snapshot from the native session. The decoder clock stays native. */
  readonly snapshot: PlaybackSnapshot | undefined;
  /** The `CODE` of the last rejected command, such as `UNSUPPORTED`. */
  readonly commandError: string | undefined;
}

export const usePlayerStore = create<PlayerStore>()(() => ({
  backend: {status: 'idle'},
  mediaId: undefined,
  snapshot: undefined,
  commandError: undefined,
}));
