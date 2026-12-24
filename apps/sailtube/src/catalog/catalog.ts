// The catalog boundary. This build ships no provider: README.md records that
// the catalog engine is a later slice. Until one is installed every screen
// that needs the catalog says so instead of showing stand-in videos.

export interface Video {
  /** The stable media id. It is the only video data that goes into a route. */
  readonly id: string;
  readonly title: string;
  readonly channelId: string;
  readonly channelTitle: string;
  /** Absent for live streams and when the provider did not report one. */
  readonly durationMs?: number;
}

export interface Channel {
  readonly id: string;
  readonly title: string;
  readonly videos: readonly Video[];
}

/** Every call rejects with an `AbortError` when its signal aborts. */
export interface CatalogProvider {
  getHomeFeed(signal: AbortSignal): Promise<readonly Video[]>;
  searchVideos(query: string, signal: AbortSignal): Promise<readonly Video[]>;
  getChannel(channelId: string, signal: AbortSignal): Promise<Channel>;
  getVideo(videoId: string, signal: AbortSignal): Promise<Video>;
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
