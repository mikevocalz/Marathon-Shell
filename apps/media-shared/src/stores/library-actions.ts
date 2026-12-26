// Favourite, trash, restore and permanent delete. Each updates every loaded
// list at once, then reports through the notice line: the success state
// ("Deleted 3 photos" with Undo) or the error with its stable code.
import {libraryCode, mediaLibrary} from '../native/media-library';
import {copy} from '../ui/copy';
import {allAssetListStores, assetListStore} from './assets';
import {useNotice} from './notice';

const fail = (code: string, text: string) => useNotice.getState().show({tone: 'error', text, code});

export async function setFavorite(ids: string[], isFavorite: boolean): Promise<boolean> {
  const library = mediaLibrary();
  if (!library.available) {
    fail(library.code, copy.actions.favouriteFailed);
    return false;
  }
  try {
    await library.object.setFavorite(ids, isFavorite);
  } catch (error) {
    fail(libraryCode(error, 'library/favorite-failed'), copy.actions.favouriteFailed);
    return false;
  }
  for (const store of allAssetListStores()) store.getState().updateLocal(ids, {isFavorite});
  if (!isFavorite) assetListStore({kind: 'favorites'}).getState().removeLocal(ids);
  useNotice.getState().show({
    tone: 'success',
    text: isFavorite ? copy.actions.favourited(ids.length) : copy.actions.unfavourited(ids.length),
  });
  return true;
}

/** Moves to Recently deleted, with Undo. */
export async function trash(ids: string[]): Promise<boolean> {
  const library = mediaLibrary();
  if (!library.available) {
    fail(library.code, copy.actions.deleteFailed(ids.length));
    return false;
  }
  try {
    await library.object.trash(ids);
  } catch (error) {
    fail(libraryCode(error, 'library/delete-failed'), copy.actions.deleteFailed(ids.length));
    return false;
  }
  for (const store of allAssetListStores()) {
    if (store !== assetListStore({kind: 'trash'})) store.getState().removeLocal(ids);
  }
  void assetListStore({kind: 'trash'}).getState().load();
  useNotice.getState().show({
    tone: 'success',
    text: copy.actions.deleted(ids.length),
    action: {label: copy.undo, run: () => void restore(ids)},
  });
  return true;
}

export async function restore(ids: string[]): Promise<boolean> {
  const library = mediaLibrary();
  if (!library.available) {
    fail(library.code, copy.actions.restoreFailed);
    return false;
  }
  try {
    await library.object.restore(ids);
  } catch (error) {
    fail(libraryCode(error, 'library/restore-failed'), copy.actions.restoreFailed);
    return false;
  }
  assetListStore({kind: 'trash'}).getState().removeLocal(ids);
  for (const store of allAssetListStores()) {
    if (store !== assetListStore({kind: 'trash'})) void store.getState().load();
  }
  useNotice.getState().show({tone: 'success', text: copy.actions.restored(ids.length)});
  return true;
}

/** Deletes for good. Callers confirm first. */
export async function deletePermanently(ids: string[]): Promise<boolean> {
  const library = mediaLibrary();
  if (!library.available) {
    fail(library.code, copy.actions.deleteFailed(ids.length));
    return false;
  }
  try {
    await library.object.deletePermanently(ids);
  } catch (error) {
    fail(libraryCode(error, 'library/delete-failed'), copy.actions.deleteFailed(ids.length));
    return false;
  }
  for (const store of allAssetListStores()) store.getState().removeLocal(ids);
  useNotice.getState().show({tone: 'success', text: copy.actions.deleted(ids.length)});
  return true;
}
