// The album list. Albums come from MediaLibrary.getAlbums(); Favourites and
// Recently deleted are fixed rows the screen adds above them.
import {create} from 'zustand';
import {isOfflineCode, libraryCode, mediaLibrary} from '../../media-shared/src/native/media-library';
import type {MediaAlbum} from '../../media-shared/src/native/media-library';
import type {ListStatus} from '../../media-shared/src/stores/assets';

interface AlbumsStore {
  status: ListStatus;
  albums: MediaAlbum[];
  load: () => Promise<void>;
}

let generation = 0;

export const useAlbums = create<AlbumsStore>()(set => ({
  status: {kind: 'idle'},
  albums: [],
  load: async () => {
    const g = ++generation;
    const library = mediaLibrary();
    if (!library.available) {
      set({status: {kind: 'error', code: library.code}, albums: []});
      return;
    }
    set({status: {kind: 'loading'}});
    try {
      const albums = await library.object.getAlbums();
      if (g === generation) set({status: {kind: 'ready'}, albums});
    } catch (error) {
      if (g !== generation) return;
      const code = libraryCode(error, 'library/failed');
      set({status: isOfflineCode(code) ? {kind: 'offline', code} : {kind: 'error', code}});
    }
  },
}));
