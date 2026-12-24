import { HybridObject } from 'nitro-core';

/**
 * One coalesced observation of a {@linkcode SailTubePlaybackSession}. The
 * decoder clock stays native; this crosses to JS a few times a second.
 */
export interface PlaybackSnapshotData {
  /** The media id passed to {@linkcode SailTubePlaybackSession.load}, or '' before the first load. */
  mediaId: string;
  /** `idle`, `loading`, `paused`, `playing`, `buffering`, `ended` or `failed`. */
  phase: string;
  positionMs: number;
  /** 0 until the backend knows the duration. */
  durationMs: number;
  bufferedMs: number;
  /**
   * '' unless `phase` is `failed`. Then one of `invalid-media-id`,
   * `unavailable-content`, `unsupported-format`, `auth-required`,
   * `network-unavailable`, `timeout` or `decoder-failure`.
   */
  errorCode: string;
}

/**
 * One playback session and the video surface it draws to. Constructing the
 * object opens the session; `dispose()` closes it, releases the surface and
 * detaches every listener. The object names no backend: `load` takes a stable
 * media id and the native side decides how that id is played.
 *
 * Rejections carry `CODE: reason` messages, as the pinned QnxWindows class does.
 */
export declare class SailTubePlaybackSession extends HybridObject {
  /** What this backend can do: any of `seek`, `background-audio`. */
  readonly capabilities: string[];
  /**
   * Replaces the current media. A `load` still in flight rejects with
   * `SESSION_REPLACED`, so a stale response cannot start the wrong video.
   */
  load(mediaId: string): Promise<void>;
  play(): Promise<void>;
  pause(): Promise<void>;
  /** Clamped to the known duration. Rejects with `UNSUPPORTED` without the `seek` capability. */
  seekTo(positionMs: number): Promise<void>;
  getSnapshot(): PlaybackSnapshotData;
  /** Delivers the current snapshot, then changes. Returns an id for {@linkcode removeListener}. */
  addOnSnapshotListener(listener: (snapshot: PlaybackSnapshotData) => void): number;
  /** Idempotent. */
  removeListener(id: number): void;
}
