// The one module that reaches the `MediaLibrary` HybridObject (out/02-native.md
// section 6.2; media-core and its C ABI are lane D). The types below are the
// TypeScript API of that spec. When the Nitro package lands, replace the
// declarations with `import type` from it and keep the exports.
import {codeOf, sharedNativeObject} from './nitro';
import {HYBRID_KEYS} from './hybrid-keys';
import type {ListenerSubscription, Native} from './nitro';

export type MediaKind = 'photo' | 'video';
export type MediaSort = 'newest' | 'oldest';
export interface MediaAsset {
  id: string;
  kind: MediaKind;
  widthPx: number;
  heightPx: number;
  createdAtMs: number;
  /** Present for videos only. */
  durationMs?: number;
  isFavorite: boolean;
  isTrashed: boolean;
  /** When a trashed asset is removed for good. Present only in the trash. */
  trashExpiresAtMs?: number;
  /** file:// path of a pre-sized thumbnail, absent until the daemon has made it. */
  thumbnailUri?: string;
  uri: string;
}
export interface MediaQuery {
  kinds: MediaKind[];
  albumId?: string;
  onlyFavorites: boolean;
  inTrash: boolean;
  sort: MediaSort;
  limit: number;
  /** Opaque cursor from the previous page. */
  after?: string;
}
export interface MediaPage {
  assets: MediaAsset[];
  next?: string;
  totalCount: number;
}
export interface MediaAlbum {
  id: string;
  title: string;
  assetCount: number;
  coverAssetId?: string;
  coverThumbnailUri?: string;
}
export type MediaChangeKind = 'inserted' | 'updated' | 'removed' | 'reset';
export interface MediaChange {
  kind: MediaChangeKind;
  assetIds: string[];
}
export interface StorageCapacity {
  totalBytes: number;
  freeBytes: number;
  libraryBytes: number;
}

export interface MediaLibrary {
  queryAssets(query: MediaQuery): Promise<MediaPage>;
  getAlbums(): Promise<MediaAlbum[]>;
  setFavorite(assetIds: string[], isFavorite: boolean): Promise<void>;
  /** Moves to trash; files stay on disk until deletePermanently or the trash expires. */
  trash(assetIds: string[]): Promise<void>;
  restore(assetIds: string[]): Promise<void>;
  deletePermanently(assetIds: string[]): Promise<void>;
  getCapacity(): Promise<StorageCapacity>;
  addOnChangedListener(onChanged: (change: MediaChange) => void): ListenerSubscription;
}

/** Days a trashed photo is kept before it is deleted for good (PHASE0 6a). */
export const TRASH_RETENTION_DAYS = 30;

/** Stable codes from rejected library calls, plus the ones this module adds. */
export const LIBRARY_CODES = [
  'library/unreachable',
  'library/permission-denied',
  'library/file-missing',
  'library/file-corrupt',
  'library/delete-failed',
  'library/restore-failed',
  'library/favorite-failed',
  'library/failed',
  /** The R1 store is full and Recently deleted has nothing left to make room (PHASE0 6a). */
  'r1/storage-full',
] as const;
export type LibraryCode = (typeof LIBRARY_CODES)[number];

/** The code of a rejected library call. Unknown failures become `library/failed`. */
export function libraryCode(error: unknown, fallback: LibraryCode = 'library/failed'): LibraryCode {
  return codeOf(error, LIBRARY_CODES, fallback);
}

/** True for codes that mean the service is not reachable at all, shown as the offline state. */
export function isOfflineCode(code: string): boolean {
  return code === 'library/unreachable';
}

/** The process-wide MediaLibrary, or why there is none. Created once, on first use. */
export function mediaLibrary(): Native<MediaLibrary> {
  return sharedNativeObject<MediaLibrary>('media-library', HYBRID_KEYS.mediaLibrary);
}
