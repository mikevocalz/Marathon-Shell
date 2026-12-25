// The asset lists and library actions over a MediaLibrary double, without
// React: paging, change events, the offline and error states, and the
// notice each action leaves.
const assert = require('node:assert/strict');
const {installNative, shared, uninstallNative} = require('./loader.cjs');

const {assetListStore, queryFor, PAGE_SIZE} = shared('src/stores/assets.ts');
const actions = shared('src/stores/library-actions.ts');
const {useNotice} = shared('src/stores/notice.ts');
const {codeOf} = shared('src/native/nitro.ts');
const {mediaLibrary} = shared('src/native/media-library.ts');
const {photoEditor} = shared('src/native/photo-editor.ts');
const {mediaInput} = shared('src/native/media-input.ts');
const {r1CameraStatus} = shared('src/native/r1-camera-status.ts');
const {visionCamera} = shared('src/native/vision-camera.ts');
const {gridRows} = shared('src/ui/PhotoGrid.tsx');
const {dateHeader, daysUntil, photos} = shared('src/ui/copy.ts');
const {HYBRID_KEYS} = shared('src/native/hybrid-keys.ts');
const {layoutFor} = shared('src/ui/theme.ts');

const asset = (n, extra = {}) => ({
  id: 'a' + n,
  kind: 'photo',
  widthPx: 480,
  heightPx: 360,
  createdAtMs: Date.UTC(2026, 11, 25, 12) - n * 3_600_000,
  isFavorite: false,
  isTrashed: false,
  uri: `file:///photos/${n}.jpg`,
  thumbnailUri: `file:///thumbs/${n}.jpg`,
  ...extra,
});

/** A MediaLibrary double holding `count` photos, paging by cursor. */
function library(count, {fail} = {}) {
  const state = {assets: Array.from({length: count}, (_, i) => asset(i)), calls: [], listener: undefined};
  class MediaLibrary {
    async queryAssets(query) {
      state.calls.push(['query', query.inTrash, query.after]);
      if (fail) throw new Error(fail);
      const pool = state.assets.filter(a => a.isTrashed === query.inTrash && (!query.onlyFavorites || a.isFavorite));
      const start = query.after ? Number(query.after) : 0;
      const page = pool.slice(start, start + query.limit);
      return {assets: page, totalCount: pool.length, next: start + query.limit < pool.length ? String(start + query.limit) : undefined};
    }
    async getAlbums() {
      return [];
    }
    async setFavorite(ids, value) {
      state.calls.push(['favorite', ids, value]);
      for (const a of state.assets) if (ids.includes(a.id)) a.isFavorite = value;
    }
    async trash(ids) {
      state.calls.push(['trash', ids]);
      if (state.trashFails) throw new Error(state.trashFails);
      for (const a of state.assets) if (ids.includes(a.id)) a.isTrashed = true;
    }
    async restore(ids) {
      state.calls.push(['restore', ids]);
      for (const a of state.assets) if (ids.includes(a.id)) a.isTrashed = false;
    }
    async deletePermanently(ids) {
      state.calls.push(['delete', ids]);
      state.assets = state.assets.filter(a => !ids.includes(a.id));
    }
    async getCapacity() {
      return {totalBytes: 1, freeBytes: 1, libraryBytes: 0};
    }
    addOnChangedListener(listener) {
      state.listener = listener;
      return {remove: () => (state.listener = undefined)};
    }
  }
  return {state, MediaLibrary};
}

async function main() {
  // Codes: a known prefix is kept, anything else falls back.
  assert.equal(codeOf(new Error('library/unreachable: no reply on the bus'), ['library/unreachable'], 'library/failed'), 'library/unreachable');
  assert.equal(codeOf(new Error('library/unknown-thing'), ['library/unreachable'], 'library/failed'), 'library/failed');
  assert.equal(codeOf('not an error', ['x/y'], 'x/z'), 'x/z');
  // Nitro prefixes sync throws with the member (HybridFunction.hpp:137, `funcName + ": " + what()`).
  const camera = ['camera/backend-unavailable'];
  for (const message of [
    'cameraPermissionStatus: camera/backend-unavailable: needs a camera source',
    'CameraFactory.cameraPermissionStatus: camera/backend-unavailable: needs a camera source',
    'CameraFactory.createPhotoOutput(...): camera/backend-unavailable: needs a camera source',
    'camera.CameraFactory.createPhotoOutput(...): camera/backend-unavailable: needs a camera source',
    'camera/backend-unavailable: no prefix on a rejected Promise',
  ])
    assert.equal(codeOf(new Error(message), camera, 'x/fallback'), 'camera/backend-unavailable', message);
  assert.equal(codeOf(new Error('CameraFactory.createPhotoOutput(...): Value is not an object'), camera, 'x/fallback'), 'x/fallback');
  assert.equal(codeOf(new Error('a sentence: camera/backend-unavailable'), camera, 'x/fallback'), 'x/fallback', 'only one member name, no spaces');

  // HybridObject keys (out/02-native.md, Amendments 2026-12-25): the marathon namespace, none bare.
  assert.deepEqual(HYBRID_KEYS, {
    mediaLibrary: 'marathon.MediaLibrary',
    photoEditor: 'marathon.PhotoEditor',
    mediaInput: 'marathon.MediaInput',
    r1CameraStatus: 'marathon.R1CameraStatus',
    cameraFactory: 'camera.CameraFactory',
  });
  {
    const lookups = [
      [mediaLibrary, 'MediaLibrary', HYBRID_KEYS.mediaLibrary],
      [photoEditor, 'PhotoEditor', HYBRID_KEYS.photoEditor],
      [mediaInput, 'MediaInput', HYBRID_KEYS.mediaInput],
      [r1CameraStatus, 'R1CameraStatus', HYBRID_KEYS.r1CameraStatus],
      [visionCamera, 'CameraFactory', HYBRID_KEYS.cameraFactory],
    ];
    for (const [lookup, bare, key] of lookups) {
      installNative({[bare]: class {}});
      assert.equal(lookup().available, false, `${bare} under its bare name is not used`);
      installNative({[key]: class {}});
      assert.equal(lookup().available, true, `${key} is found`);
    }
    uninstallNative();
  }

  // Query shape per scope.
  assert.deepEqual(queryFor({kind: 'trash'}), {kinds: ['photo', 'video'], albumId: undefined, onlyFavorites: false, inTrash: true, sort: 'newest', limit: PAGE_SIZE, after: undefined});
  assert.equal(queryFor({kind: 'album', albumId: 'x'}, 'c').albumId, 'x');

  // Without a MediaLibrary class the list is an error with the missing object's code.
  uninstallNative();
  const lib = assetListStore({kind: 'library'});
  await lib.getState().load();
  assert.deepEqual(lib.getState().status, {kind: 'error', code: 'media-library/nitro-not-installed'});

  // Daemon down: offline with library/unreachable.
  installNative({[HYBRID_KEYS.mediaLibrary]: library(3, {fail: 'library/unreachable: daemon not on the bus'}).MediaLibrary});
  await lib.getState().load();
  assert.deepEqual(lib.getState().status, {kind: 'offline', code: 'library/unreachable'});

  // A real page: ready, then loadMore appends the next page without duplicates.
  const {state, MediaLibrary} = library(PAGE_SIZE + 5);
  installNative({[HYBRID_KEYS.mediaLibrary]: MediaLibrary});
  await lib.getState().load();
  assert.deepEqual(lib.getState().status, {kind: 'ready'});
  assert.equal(lib.getState().assets.length, PAGE_SIZE);
  assert.equal(lib.getState().totalCount, PAGE_SIZE + 5);
  await lib.getState().loadMore();
  assert.equal(lib.getState().assets.length, PAGE_SIZE + 5);
  assert.equal(lib.getState().next, undefined);
  await lib.getState().loadMore();
  assert.equal(state.calls.filter(c => c[0] === 'query').length, 2, 'no request past the last page');

  // A failed next page keeps the list and says so on the notice line.
  {
    const {state: s2, MediaLibrary: L2} = library(PAGE_SIZE + 5);
    installNative({[HYBRID_KEYS.mediaLibrary]: L2});
    const fav = assetListStore({kind: 'album', albumId: 'paging'});
    await fav.getState().load();
    const query = L2.prototype.queryAssets;
    L2.prototype.queryAssets = async () => {
      throw new Error('library/failed: io');
    };
    await fav.getState().loadMore();
    assert.deepEqual(fav.getState().status, {kind: 'ready'});
    assert.equal(fav.getState().loadingMore, false);
    assert.equal(useNotice.getState().notice.code, 'library/failed');
    L2.prototype.queryAssets = query;
    await fav.getState().loadMore();
    assert.equal(fav.getState().assets.length, PAGE_SIZE + 5, 'paging works again');
    useNotice.getState().clear();
    installNative({[HYBRID_KEYS.mediaLibrary]: MediaLibrary});
    void s2;
  }

  // Removed outside the app: the change event drops it.
  state.listener({kind: 'removed', assetIds: ['a0']});
  assert.equal(lib.getState().assets[0].id, 'a1');

  // Trash: success notice with Undo; the photo leaves the library and appears in Recently deleted.
  const trashList = assetListStore({kind: 'trash'});
  assert.equal(await actions.trash(['a1', 'a2']), true);
  assert.equal(lib.getState().assets.some(a => a.id === 'a1'), false);
  assert.equal(useNotice.getState().notice.tone, 'success');
  assert.equal(useNotice.getState().notice.text, 'Deleted 2 photos');
  await new Promise(setImmediate);
  assert.deepEqual(trashList.getState().assets.map(a => a.id), ['a1', 'a2']);
  // Undo restores both.
  useNotice.getState().notice.action.run();
  await new Promise(setImmediate);
  assert.deepEqual(state.calls.find(c => c[0] === 'restore'), ['restore', ['a1', 'a2']]);
  assert.equal(useNotice.getState().notice.text, 'Restored 2 photos');
  assert.equal(trashList.getState().assets.length, 0);

  // A failed trash keeps the photo and shows the error with its code.
  state.trashFails = 'library/delete-failed: file busy';
  assert.equal(await actions.trash(['a3']), false);
  assert.deepEqual(useNotice.getState().notice, {tone: 'error', text: "Couldn't delete 1 photo. They may be in use. Try again.", code: 'library/delete-failed'});
  assert.equal(lib.getState().assets.some(a => a.id === 'a3'), true);
  state.trashFails = undefined;

  // Favourite updates every loaded list.
  await actions.setFavorite(['a3'], true);
  assert.equal(lib.getState().assets.find(a => a.id === 'a3').isFavorite, true);
  assert.equal(useNotice.getState().notice.text, 'Added 1 photo to Favourites');

  // Permanent delete.
  await actions.deletePermanently(['a3']);
  assert.equal(lib.getState().assets.some(a => a.id === 'a3'), false);
  useNotice.getState().clear();

  // Grid rows: headers by day, rows of N, headers off in flat lists.
  const now = Date.UTC(2026, 11, 25, 18);
  const rows = gridRows([asset(0), asset(1), asset(2), asset(30)], 2, now);
  assert.deepEqual(rows.map(r => (r.type === 'header' ? r.title : r.cells.map(c => c.id).join(','))), ['Today', 'a0,a1', 'a2', 'Yesterday', 'a30']);
  assert.equal(rows[2].firstIndex, 2);
  assert.equal(gridRows([asset(0), asset(30)], 3, now, false).length, 1);
  assert.equal(dateHeader(now, now), 'Today');
  assert.equal(daysUntil(now + 29.2 * 86_400_000, now), 30);
  assert.equal(daysUntil(now - 1, now), 0);
  assert.equal(photos(1), '1 photo');

  // Layouts: R1 (480 x 640) is compact with 80 px targets and two columns.
  assert.deepEqual(layoutFor(480, 640, true), {compact: true, width: 480, height: 640, target: 80, columns: 2});
  assert.equal(layoutFor(400, 860, false).compact, false);
  assert.equal(layoutFor(400, 860, false).columns, 4);
  assert.equal(layoutFor(1200, 800, false).columns, 6);

  console.log('PASS asset lists, library actions and grid rows');
}

main().catch(error => {
  console.error(error);
  process.exit(1);
});
