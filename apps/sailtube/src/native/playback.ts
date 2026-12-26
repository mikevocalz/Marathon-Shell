import type {
  PlaybackSnapshotData,
  SailTubePlaybackSession,
} from '../../native/specs/SailTubePlaybackSession.nitro';
import {createNativeObject, oneOf, subscription} from './nitro';
import type {ListenerSubscription, Native} from './nitro';

const PHASES = ['idle', 'loading', 'paused', 'playing', 'buffering', 'ended', 'failed'] as const;
const ERRORS = [
  'invalid-media-id',
  'unavailable-content',
  'unsupported-format',
  'auth-required',
  'network-unavailable',
  'timeout',
  'decoder-failure',
] as const;

export type PlaybackPhase = Exclude<(typeof PHASES)[number], 'failed'>;
export type PlaybackErrorCode = (typeof ERRORS)[number];

interface Progress {
  readonly mediaId: string;
  readonly positionMs: number;
  readonly durationMs: number;
  readonly bufferedMs: number;
}

/** A coalesced observation of the session. `errorCode` exists only on the failed variant. */
export type PlaybackSnapshot =
  | (Progress & {readonly phase: PlaybackPhase})
  | (Progress & {readonly phase: 'failed'; readonly errorCode: PlaybackErrorCode});

export interface MediaSource {
  readonly mediaId: string;
  readonly url: string;
  /** The tallest picture to decode when the media carries several. */
  readonly maxHeight: number;
  readonly startMs: number;
}

/** Where the video goes, in the app's units from its top left corner. */
export interface SurfaceFrame {
  readonly x: number;
  readonly y: number;
  readonly width: number;
  readonly height: number;
  /** 90 fills a portrait frame with a landscape picture. */
  readonly rotation: 0 | 90;
}

/** The typed face of {@linkcode SailTubePlaybackSession}. */
export interface PlaybackSession {
  readonly canSeek: boolean;
  readonly canSetRate: boolean;
  readonly canShowCaptions: boolean;
  /** Opens `source` paused at `startMs`. */
  load(source: MediaSource): Promise<void>;
  play(): Promise<void>;
  pause(): Promise<void>;
  seekTo(positionMs: number): Promise<void>;
  setRate(rate: number): Promise<void>;
  /** Places the video behind the app's views, or hides it when `frame` is absent. */
  setSurface(frame: SurfaceFrame | undefined): void;
  /** Draws a caption over the video. An empty string removes it. */
  setCaption(text: string): void;
  /** Delivers the current snapshot, then changes. */
  addOnSnapshotListener(listener: (snapshot: PlaybackSnapshot) => void): ListenerSubscription;
}

function toSnapshot(data: PlaybackSnapshotData): PlaybackSnapshot {
  const progress = {
    mediaId: data.mediaId,
    positionMs: data.positionMs,
    durationMs: data.durationMs,
    bufferedMs: data.bufferedMs,
  };
  const phase = oneOf(PHASES, data.phase, 'playback phase');
  if (phase === 'failed') {
    return {...progress, phase, errorCode: oneOf(ERRORS, data.errorCode, 'playback error')};
  }
  return {...progress, phase};
}

/** Opens a playback session, or reports why this host has none. */
export function openPlaybackSession(): Native<PlaybackSession> {
  const created = createNativeObject<SailTubePlaybackSession>('SailTubePlaybackSession');
  if (!created.available) return created;
  const native = created.object;
  const {capabilities} = native;
  return {
    available: true,
    object: {
      canSeek: capabilities.includes('seek'),
      canSetRate: capabilities.includes('rate'),
      canShowCaptions: capabilities.includes('captions'),
      load: ({mediaId, url, maxHeight, startMs}) => native.load(mediaId, url, maxHeight, startMs),
      play: () => native.play(),
      pause: () => native.pause(),
      seekTo: positionMs => native.seekTo(positionMs),
      setRate: rate => native.setRate(rate),
      setSurface: frame =>
        frame === undefined
          ? native.setSurface(0, 0, 0, 0, 0)
          : native.setSurface(frame.x, frame.y, frame.width, frame.height, frame.rotation),
      setCaption: text => native.setCaption(text),
      addOnSnapshotListener: listener =>
        subscription(
          id => native.removeListener(id),
          native.addOnSnapshotListener((mediaId, phase, positionMs, durationMs, bufferedMs, errorCode) =>
            listener(toSnapshot({mediaId, phase, positionMs, durationMs, bufferedMs, errorCode}))
          )
        ),
    },
  };
}
