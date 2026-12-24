import {create} from 'zustand';
import {CatalogError, getCatalogProvider} from '../catalog/catalog';
import type {CatalogErrorCode, CatalogProvider, Channel, Video} from '../catalog/catalog';

/** One catalog request. `not-configured` means this build has no catalog provider. */
export type Loadable<T> =
  | {readonly status: 'idle' | 'not-configured' | 'loading'}
  | {readonly status: 'error'; readonly code: CatalogErrorCode}
  | {readonly status: 'ready'; readonly data: T};

type Slot = 'home' | 'search' | 'channel' | 'video';

interface CatalogStore {
  readonly home: Loadable<readonly Video[]>;
  readonly search: Loadable<readonly Video[]>;
  readonly channel: Loadable<Channel>;
  readonly video: Loadable<Video>;
  /** What is typed in the search field. Nothing renders from it. */
  readonly draft: string;
  /** Submitted queries, newest first. Kept for this run only. */
  readonly recent: readonly string[];
  loadHome(): void;
  submitSearch(query: string): void;
  loadChannel(channelId: string): void;
  loadVideo(videoId: string): void;
  /** Forgets search results, such as after the search server changed. */
  resetSearch(): void;
  setDraft(draft: string): void;
  clearRecent(): void;
}

const IDLE = {status: 'idle'} as const;
const RECENT_LIMIT = 8;
const inFlight: Partial<Record<Slot, AbortController>> = {};

export const useCatalogStore = create<CatalogStore>()((set, get) => {
  // Starting a request aborts the one before it in the same slot, and an
  // aborted request never publishes, so a slow old response cannot replace a
  // newer one.
  function run<T>(
    slot: Slot,
    request: (provider: CatalogProvider, signal: AbortSignal) => Promise<T>
  ): void {
    const publish = (value: Loadable<T>) => set({[slot]: value} as Partial<CatalogStore>);
    inFlight[slot]?.abort();
    const provider = getCatalogProvider();
    if (!provider) {
      publish({status: 'not-configured'});
      return;
    }
    const controller = new AbortController();
    inFlight[slot] = controller;
    publish({status: 'loading'});
    request(provider, controller.signal).then(
      data => {
        if (!controller.signal.aborted) publish({status: 'ready', data});
      },
      (error: unknown) => {
        if (controller.signal.aborted) return;
        publish({status: 'error', code: error instanceof CatalogError ? error.code : 'network-unavailable'});
      }
    );
  }

  return {
    home: IDLE,
    search: IDLE,
    channel: IDLE,
    video: IDLE,
    draft: '',
    recent: [],
    loadHome: () => run('home', (provider, signal) => provider.getHomeFeed(signal)),
    submitSearch(text) {
      const query = text.trim();
      if (query === '') return;
      const recent = [query, ...get().recent.filter(past => past !== query)];
      set({recent: recent.slice(0, RECENT_LIMIT)});
      run('search', (provider, signal) => provider.searchVideos(query, signal));
    },
    loadChannel: id => run('channel', (provider, signal) => provider.getChannel(id, signal)),
    loadVideo: id => run('video', (provider, signal) => provider.getVideo(id, signal)),
    resetSearch() {
      inFlight.search?.abort();
      set({search: IDLE});
    },
    setDraft: draft => set({draft}),
    clearRecent: () => set({recent: []}),
  };
});
