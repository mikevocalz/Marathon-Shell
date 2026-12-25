// Room left for photos, read from MediaLibrary.getCapacity() when the
// viewfinder or Settings opens and after each photo. On the R1 the store
// holds about 150-170 photos (PHASE0 6a), so the viewfinder shows the count.
import {create} from 'zustand';
import {isOfflineCode, libraryCode, mediaLibrary} from '../../media-shared/src/native/media-library';
import type {StorageCapacity} from '../../media-shared/src/native/media-library';

export type CapacityStatus =
  | {kind: 'loading'}
  | {kind: 'ready'; capacity: StorageCapacity}
  | {kind: 'error'; code: string}
  | {kind: 'offline'; code: string};

/** Average R1 JPEG at q85, 360 x 480, measured 2026-12-25 (68.5 KB), rounded up. */
export const R1_PHOTO_BYTES = 70_000;
/** At or below this many photos left the line suggests deleting some. */
export const LOW_PHOTOS_LEFT = 20;

/**
 * Photos that still fit. Uses the library's own average when it has photos,
 * else the measured R1 average. Rounded down: "about 40" never means 39.6.
 */
export function photosLeft(capacity: StorageCapacity, photoCount: number): number {
  const average = photoCount > 0 && capacity.libraryBytes > 0 ? capacity.libraryBytes / photoCount : R1_PHOTO_BYTES;
  return Math.max(0, Math.floor(capacity.freeBytes / average));
}

let request = 0;

export const useCapacity = create<{status: CapacityStatus; load: () => Promise<void>}>()(set => ({
  status: {kind: 'loading'},
  load: async () => {
    const r = ++request;
    const library = mediaLibrary();
    if (!library.available) return set({status: {kind: 'error', code: library.code}});
    try {
      const capacity = await library.object.getCapacity();
      if (r === request) set({status: {kind: 'ready', capacity}});
    } catch (error) {
      if (r !== request) return;
      const code = libraryCode(error, 'library/failed');
      set({status: isOfflineCode(code) ? {kind: 'offline', code} : {kind: 'error', code}});
    }
  },
}));
