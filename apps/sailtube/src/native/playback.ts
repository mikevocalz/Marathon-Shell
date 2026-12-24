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

/** The typed face of {@linkcode SailTubePlaybackSession}. */
export interface PlaybackSession {
  readonly canSeek: boolean;
  load(mediaId: string): Promise<void>;
  play(): Promise<void>;
  pause(): Promise<void>;
  seekTo(positionMs: number): Promise<void>;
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
  return {
    available: true,
    object: {
      canSeek: native.capabilities.includes('seek'),
      load: mediaId => native.load(mediaId),
      play: () => native.play(),
      pause: () => native.pause(),
      seekTo: positionMs => native.seekTo(positionMs),
      addOnSnapshotListener: listener =>
        subscription(
          id => native.removeListener(id),
          native.addOnSnapshotListener(data => listener(toSnapshot(data)))
        ),
    },
  };
}
