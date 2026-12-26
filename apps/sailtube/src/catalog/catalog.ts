// The catalog boundary. Screens and stores know videos, channels and streams;
// only the installed provider knows which service they come from.

export interface Video {
  /** The stable media id. It is the only video data that goes into a route. */
  readonly id: string;
  readonly title: string;
  readonly channelId: string;
  readonly channelTitle: string;
  /** Absent for live streams and when the provider did not report one. */
  readonly durationMs?: number;
  readonly thumbnailUrl?: string;
}

/** What the player opens. */
export interface MediaStream {
  /** An `https:` media file or HLS playlist. */
  readonly url: string;
  /** The heights the person can choose between, ascending. Empty when there is one. */
  readonly heights: readonly number[];
}

export interface CaptionTrack {
  /** The language tag, such as `en`. */
  readonly id: string;
  readonly label: string;
  readonly url: string;
}

export interface Channel {
  readonly id: string;
  readonly title: string;
  readonly videos: readonly Video[];
}

/** Every call rejects with an `AbortError` when its signal aborts, and with a `CatalogError` when it fails. */
export interface CatalogProvider {
  getHomeFeed(signal: AbortSignal): Promise<readonly Video[]>;
  searchVideos(query: string, signal: AbortSignal): Promise<readonly Video[]>;
  getChannel(channelId: string, signal: AbortSignal): Promise<Channel>;
  getVideo(videoId: string, signal: AbortSignal): Promise<Video>;
  /** The best stream no taller than `maxHeight`, or the smallest one there is. */
  getStream(videoId: string, maxHeight: number, signal: AbortSignal): Promise<MediaStream>;
  getCaptionTracks(videoId: string, signal: AbortSignal): Promise<readonly CaptionTrack[]>;
  /** The WebVTT text of a track. */
  getCaptionText(track: CaptionTrack, signal: AbortSignal): Promise<string>;
}

/** Why a catalog call failed. Each has its own message on screen. */
export type CatalogErrorCode =
  | 'invalid-media-id'
  | 'unavailable-content'
  | 'unsupported-format'
  | 'auth-required'
  | 'network-unavailable'
  | 'timeout'
  | 'malformed-response';

export class CatalogError extends Error {
  readonly code: CatalogErrorCode;
  constructor(code: CatalogErrorCode, detail: string) {
    super(`${code}: ${detail}`);
    this.name = 'CatalogError';
    this.code = code;
  }
}

let installed: CatalogProvider | undefined;

/** Installs the provider the app reads from. Called once at startup by the build that carries one. */
export function installCatalogProvider(provider: CatalogProvider | undefined): void {
  installed = provider;
}

/** The installed provider, or `undefined` when this build has none. */
export function getCatalogProvider(): CatalogProvider | undefined {
  return installed;
}
