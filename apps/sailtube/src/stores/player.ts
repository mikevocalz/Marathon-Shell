import {create} from 'zustand';
import type {CaptionTrack, CatalogErrorCode} from '../catalog/catalog';
import type {UnavailableReason} from '../native/nitro';
import type {PlaybackSnapshot} from '../native/playback';

/** The playback backend as the UI needs it. `idle` means nothing has asked for playback yet. */
export type PlaybackBackend =
  | {readonly status: 'idle'}
  | {readonly status: 'unavailable'; readonly reason: UnavailableReason}
  | {
      readonly status: 'ready';
      readonly canSeek: boolean;
      readonly canSetRate: boolean;
      readonly canShowCaptions: boolean;
    };

interface PlayerStore {
  readonly backend: PlaybackBackend;
  /** The media id last sent to the session, or `undefined` before the first one. */
  readonly mediaId: string | undefined;
  /** The latest coalesced snapshot from the native session. The decoder clock stays native. */
  readonly snapshot: PlaybackSnapshot | undefined;
  /** Why the catalog had no stream for `mediaId`. */
  readonly streamError: CatalogErrorCode | undefined;
  /** The `CODE` of the last rejected command, such as `UNSUPPORTED`. */
  readonly commandError: string | undefined;
  /** The picture is turned a quarter for full screen, so text over it turns too. */
  readonly turned: boolean;
  readonly rate: number;
  /** The tallest picture to decode. The R1 decodes in software onto a 480-pixel-wide screen. */
  readonly maxHeight: number;
  /** The heights this media offers, ascending. Empty when there is no choice. */
  readonly heights: readonly number[];
  readonly captionTracks: readonly CaptionTrack[];
  /** The chosen caption language. Kept for the next video, which may not have it. */
  readonly captionLanguage: string | undefined;
}

export const usePlayerStore = create<PlayerStore>()(() => ({
  backend: {status: 'idle'},
  mediaId: undefined,
  snapshot: undefined,
  streamError: undefined,
  commandError: undefined,
  turned: false,
  rate: 1,
  maxHeight: 360,
  heights: [],
  captionTracks: [],
  captionLanguage: undefined,
}));

/** The height that plays under the current limit, or `undefined` when the media offers no choice. */
export function playingHeight(heights: readonly number[], maxHeight: number): number | undefined {
  return heights.filter(height => height <= maxHeight).at(-1) ?? heights[0];
}
