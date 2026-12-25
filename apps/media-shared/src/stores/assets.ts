// Paged asset lists over MediaLibrary: the library, an album, Favourites and
// Recently deleted each get one store, created on first use and kept for
// the process, so Back returns to a list that is already loaded.
import {createStore, useStore} from 'zustand';
import {copy} from '../ui/copy';
import {useNotice} from './notice';
import {isOfflineCode, libraryCode, mediaLibrary} from '../native/media-library';
import type {MediaAsset, MediaChange, MediaQuery} from '../native/media-library';

export type ListStatus =
  | {kind: 'idle'}
  | {kind: 'loading'}
  | {kind: 'ready'}
  /** A call failed; what is already loaded stays. */
  | {kind: 'error'; code: string}
  /** The library service cannot be reached. */
  | {kind: 'offline'; code: string};

export interface AssetListStore {
  status: ListStatus;
  assets: MediaAsset[];
  totalCount: number;
  next?: string;
  loadingMore: boolean;
  load: () => Promise<void>;
  loadMore: () => Promise<void>;
  applyChange: (change: MediaChange) => void;
  /** Drops ids locally after an action, before the change event arrives. */
  removeLocal: (ids: readonly string[]) => void;
  updateLocal: (ids: readonly string[], patch: Partial<MediaAsset>) => void;
}

export type AssetScope =
  | {kind: 'library'}
  | {kind: 'favorites'}
  | {kind: 'album'; albumId: string}
  | {kind: 'trash'};

/** Page size: about ten R1 screens of a two-column grid. */
export const PAGE_SIZE = 120;

export function queryFor(scope: AssetScope, after?: string): MediaQuery {
  return {
    kinds: ['photo', 'video'],
    albumId: scope.kind === 'album' ? scope.albumId : undefined,
    onlyFavorites: scope.kind === 'favorites',
    inTrash: scope.kind === 'trash',
    sort: 'newest',
    limit: PAGE_SIZE,
    after,
  };
}

const statusFor = (error: unknown): ListStatus => {
  const code = libraryCode(error);
  return isOfflineCode(code) ? {kind: 'offline', code} : {kind: 'error', code};
};

function createAssetListStore(scope: AssetScope) {
  let request = 0;
  let subscription: {remove(): void} | undefined;
  let subscribedTo: object | undefined;
  return createStore<AssetListStore>()((set, get) => ({
    status: {kind: 'idle'},
    assets: [],
    totalCount: 0,
    next: undefined,
    loadingMore: false,

    load: async () => {
      const library = mediaLibrary();
      if (!library.available) {
        set({status: {kind: 'error', code: library.code}, assets: [], totalCount: 0, next: undefined});
        return;
      }
      // One change listener per library object; a new Nitro install gets a new one.
      if (subscribedTo !== library.object) {
        subscription?.remove();
        subscription = library.object.addOnChangedListener(c => get().applyChange(c));
        subscribedTo = library.object;
      }
      const id = ++request;
      // A newer first page supersedes any page still loading below it.
      set({status: {kind: 'loading'}, loadingMore: false});
      try {
        const page = await library.object.queryAssets(queryFor(scope));
        if (id !== request) return;
        set({status: {kind: 'ready'}, assets: page.assets, totalCount: page.totalCount, next: page.next});
      } catch (error) {
        if (id === request) set({status: statusFor(error)});
      }
    },

    loadMore: async () => {
      const {next, loadingMore, status} = get();
      const library = mediaLibrary();
      if (next === undefined || loadingMore || status.kind !== 'ready' || !library.available) return;
      const id = request;
      set({loadingMore: true});
      try {
        const page = await library.object.queryAssets(queryFor(scope, next));
        if (id !== request) return;
        const seen = new Set(get().assets.map(a => a.id));
        set({
          assets: [...get().assets, ...page.assets.filter(a => !seen.has(a.id))],
          totalCount: page.totalCount,
          next: page.next,
        });
      } catch (error) {
        // What is loaded stays on screen; the failure goes to the notice line.
        if (id === request) useNotice.getState().show({tone: 'error', text: copy.library.loadMoreFailed, code: libraryCode(error)});
      } finally {
        if (id === request) set({loadingMore: false});
      }
    },

    applyChange: change => {
      if (change.kind === 'removed') {
        get().removeLocal(change.assetIds);
        return;
      }
      // Inserted, updated and reset can change order and membership: reload the first page.
      void get().load();
    },

    removeLocal: ids => {
      const drop = new Set(ids);
      const assets = get().assets.filter(a => !drop.has(a.id));
      set({assets, totalCount: Math.max(0, get().totalCount - (get().assets.length - assets.length))});
    },

    updateLocal: (ids, patch) => {
      const change = new Set(ids);
      set({assets: get().assets.map(a => (change.has(a.id) ? {...a, ...patch} : a))});
    },
  }));
}

const stores = new Map<string, ReturnType<typeof createAssetListStore>>();

export const scopeKey = (scope: AssetScope) => (scope.kind === 'album' ? `album:${scope.albumId}` : scope.kind);

export function assetListStore(scope: AssetScope) {
  const key = scopeKey(scope);
  let store = stores.get(key);
  if (store === undefined) {
    store = createAssetListStore(scope);
    stores.set(key, store);
  }
  return store;
}

export function useAssetList<T>(scope: AssetScope, selector: (store: AssetListStore) => T): T {
  return useStore(assetListStore(scope), selector);
}

/** Every loaded list, for actions that change several (trash removes from library and album). */
export function allAssetListStores() {
  return [...stores.values()];
}

/** The loaded asset with this id in any list. */
export function findLoadedAsset(id: string): MediaAsset | undefined {
  for (const store of stores.values()) {
    const found = store.getState().assets.find(a => a.id === id);
    if (found) return found;
  }
  return undefined;
}
