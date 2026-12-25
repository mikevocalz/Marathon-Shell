// Free space for photos, read from MediaLibrary.getCapacity() when Settings opens.
import {create} from 'zustand';
import {isOfflineCode, libraryCode, mediaLibrary} from '../../media-shared/src/native/media-library';
import type {StorageCapacity} from '../../media-shared/src/native/media-library';

export type CapacityStatus =
  | {kind: 'loading'}
  | {kind: 'ready'; capacity: StorageCapacity}
  | {kind: 'error'; code: string}
  | {kind: 'offline'; code: string};

let request = 0;

export const useCapacity = create<{status: CapacityStatus; load: () => Promise<void>}>()(set => ({
  status: {kind: 'loading'},
  load: async () => {
    const r = ++request;
    const library = mediaLibrary();
    if (!library.available) return set({status: {kind: 'error', code: library.code}});
    set({status: {kind: 'loading'}});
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
