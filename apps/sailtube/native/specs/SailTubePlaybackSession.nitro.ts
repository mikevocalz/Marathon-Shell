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
 * detaches every listener. The catalog provider resolves a media id to a URL;
 * the session keeps the id only to label its snapshots.
 *
 * Rejections carry `CODE: reason` messages, as the pinned QnxWindows class does.
 */
export declare class SailTubePlaybackSession extends HybridObject {
  /** What this backend can do: any of `seek`, `rate`, `captions`, `background-audio`. */
  readonly capabilities: string[];
  /**
   * Replaces the current media with the `https:` file or HLS playlist at `url`,
   * paused at `startMs`. When the media carries several video tracks, the
   * tallest one no higher than `maxHeight` is decoded. A `load` still in flight
   * rejects with `SESSION_REPLACED`, so a stale response cannot start the wrong
   * video.
   */
  load(mediaId: string, url: string, maxHeight: number, startMs: number): Promise<void>;
  play(): Promise<void>;
  pause(): Promise<void>;
  /** Clamped to the known duration. Rejects with `UNSUPPORTED` without the `seek` capability. */
  seekTo(positionMs: number): Promise<void>;
  /** 1 is normal speed. Clamped to 0.25 through 4 and kept across loads. */
  setRate(rate: number): Promise<void>;
  /**
   * Places the video in the app's own units, relative to the app's top left
   * corner. `rotation` is 0, or 90 to fill a portrait screen with a landscape
   * picture. A width or height of 0 hides the video and leaves it playing.
   */
  setSurface(x: number, y: number, width: number, height: number, rotation: number): void;
  /** Draws one caption over the lower part of the video. An empty string removes it. */
  setCaption(text: string): void;
  getSnapshot(): PlaybackSnapshotData;
  /**
   * Delivers the current snapshot, then changes. Returns an id for
   * {@linkcode removeListener}. The fields of {@linkcode PlaybackSnapshotData}
   * arrive as arguments, because the pinned generator converts structs only in
   * the generated file and a native callback is called from elsewhere.
   */
  addOnSnapshotListener(
    listener: (
      mediaId: string,
      phase: string,
      positionMs: number,
      durationMs: number,
      bufferedMs: number,
      errorCode: string
    ) => void
  ): number;
  /** Idempotent. */
  removeListener(id: number): void;
}
