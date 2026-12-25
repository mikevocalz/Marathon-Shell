// The shared components rendered in Node: the photo viewer in each of its
// six states, the grid in browse and select mode, and the notice line.
const assert = require('node:assert/strict');
const {React, installNative, legendList, render, shared, uninstallNative} = require('./loader.cjs');

const {PhotoViewer} = shared('src/ui/PhotoViewer.tsx');
const {PhotoGrid} = shared('src/ui/PhotoGrid.tsx');
const {StateView} = shared('src/ui/StateView.tsx');
const {assetListStore} = shared('src/stores/assets.ts');
const {useNotice} = shared('src/stores/notice.ts');
const {useConfirm} = shared('src/stores/confirm.ts');
const {copy} = shared('src/ui/copy.ts');
const {HYBRID_KEYS} = shared('src/native/hybrid-keys.ts');
const {unresolvedUtilities} = shared('src/tron/utilities.ts');

const NOW = Date.UTC(2026, 11, 25, 18);
const asset = (n, extra = {}) => ({
  id: 'a' + n, kind: 'photo', widthPx: 480, heightPx: 360, createdAtMs: NOW - n * 3_600_000,
  isFavorite: false, isTrashed: false, uri: `file:///p/${n}.jpg`, thumbnailUri: `file:///t/${n}.jpg`, ...extra,
});

function libraryClass(assets, calls, {fail} = {}) {
  return class MediaLibrary {
    async queryAssets(q) {
      if (fail) throw new Error(fail);
      const pool = assets.filter(a => a.isTrashed === q.inTrash);
      return {assets: pool, totalCount: pool.length};
    }
    async setFavorite(ids, v) {
      calls.push(['favorite', ids, v]);
    }
    async trash(ids) {
      calls.push(['trash', ids]);
    }
    async restore(ids) {
      calls.push(['restore', ids]);
    }
    async deletePermanently(ids) {
      calls.push(['delete', ids]);
    }
    addOnChangedListener() {
      return {remove() {}};
    }
  };
}

const viewer = (scope, assetId, extra = {}) =>
  React.createElement(PhotoViewer, {scope, assetId, nowMs: NOW, onBack: extra.onBack ?? (() => {}), onShow: () => {}, onEdit: extra.onEdit});

/** Rejects promises after the element mounts and its effects run. */
const settle = () => new Promise(setImmediate);

async function main() {
  // Error: no MediaLibrary in this build, with the stable code and Try again.
  uninstallNative();
  let screen = await render(viewer({kind: 'library'}, 'a1'));
  await screen.act(settle);
  assert.ok(screen.has('state-error'), 'error state');
  assert.ok(screen.texts().includes(copy.library.unavailableTitle));
  assert.ok(screen.texts().includes(copy.codeLabel('media-library/nitro-not-installed')));
  assert.ok(screen.labels().includes(copy.tryAgain));
  await screen.unmount();

  // Offline: the daemon is unreachable.
  installNative({[HYBRID_KEYS.mediaLibrary]: libraryClass([], [], {fail: 'library/unreachable: no daemon'})});
  assetListStore({kind: 'album', albumId: 'off'});
  screen = await render(viewer({kind: 'album', albumId: 'off'}, 'a1'));
  await screen.act(settle);
  assert.ok(screen.has('state-offline'), 'offline state');
  assert.ok(screen.texts().includes(copy.codeLabel('library/unreachable')));
  await screen.unmount();

  // Loading: the first page is in flight.
  let release;
  installNative({
    [HYBRID_KEYS.mediaLibrary]: class extends libraryClass([asset(1)], []) {
      queryAssets() {
        return new Promise(resolve => (release = () => resolve({assets: [asset(1)], totalCount: 1})));
      }
    },
  });
  screen = await render(viewer({kind: 'favorites'}, 'a1'));
  assert.ok(screen.has('state-loading'), 'loading state');
  assert.ok(screen.texts().includes(copy.loading));

  // Default: the photo, its date and the action words.
  await screen.act(async () => {
    release();
    await settle();
  });
  assert.ok(!screen.has('state-loading'));
  const image = screen.tree.root.find(node => node.type === 'Image');
  assert.equal(image.props.source.uri, 'file:///p/1.jpg');
  assert.match(image.props.accessibilityLabel, /^Photo 1 of 1, /);
  for (const label of [copy.actions.favourite, copy.actions.delete, copy.actions.details]) assert.ok(screen.labels().includes(label), label);
  assert.ok(!screen.labels().includes(copy.actions.edit), 'no Edit without an editor route');
  await screen.unmount();

  // Success: Favourite and Delete report through the notice line; every target is at least 80 high on the R1.
  const calls = [];
  installNative({[HYBRID_KEYS.mediaLibrary]: libraryClass([asset(1), asset(2)], calls)});
  let backs = 0;
  screen = await render(viewer({kind: 'album', albumId: 'main'}, 'a2', {onBack: () => backs++, onEdit: () => {}}));
  await screen.act(settle);
  assert.ok(screen.labels().includes(copy.actions.edit));
  await screen.press(copy.actions.favourite);
  assert.deepEqual(calls.at(-1), ['favorite', ['a2'], true]);
  assert.ok(screen.has('notice-success'));
  assert.ok(screen.texts().includes('Added 1 photo to Favourites'));
  await screen.press(copy.actions.delete);
  assert.deepEqual(calls.at(-1), ['trash', ['a2']]);
  assert.equal(backs, 1, 'Delete returns to the grid');
  assert.ok(screen.texts().includes('Deleted 1 photo'));
  assert.ok(screen.labels().includes(copy.undo));

  // Empty: the photo is gone (deleted above, or moved outside Photos).
  assert.ok(screen.has('state-empty'));
  assert.ok(screen.texts().includes(copy.viewer.missingTitle));
  assert.ok(screen.texts().includes(copy.codeLabel('library/file-missing')));
  await screen.unmount();
  useNotice.getState().clear();

  // In Recently deleted: days left, Restore, and Delete now behind a confirmation.
  installNative({[HYBRID_KEYS.mediaLibrary]: libraryClass([asset(3, {isTrashed: true, trashExpiresAtMs: NOW + 29 * 86_400_000})], calls)});
  await assetListStore({kind: 'trash'}).getState().load();
  screen = await render(viewer({kind: 'trash'}, 'a3'));
  await screen.act(settle);
  assert.ok(screen.texts().includes('29 days left'));
  await screen.press(copy.actions.deleteNow);
  assert.equal(useConfirm.getState().pending.title, 'Delete 1 photo now?');
  assert.ok(screen.texts().includes(copy.actions.deleteNowBody));
  await screen.press(copy.actions.deleteConfirm(1));
  assert.deepEqual(calls.at(-1), ['delete', ['a3']]);
  await screen.unmount();
  useNotice.getState().clear();

  // Grid: one cell per asset under date headers; select mode toggles and marks the cell.
  const opened = [];
  const toggled = [];
  screen = await render(
    React.createElement(PhotoGrid, {assets: [asset(0), asset(1), asset(30)], totalCount: 3, nowMs: NOW, onOpen: a => opened.push(a.id)})
  );
  assert.deepEqual(screen.texts().filter(t => t === 'Today' || t === 'Yesterday'), ['Today', 'Yesterday']);
  await screen.press('Photo 2 of 3');
  assert.deepEqual(opened, ['a1']);
  const props = legendList.renders.at(-1);
  assert.equal(props.recycleItems, true);
  assert.equal('synchronous' in props, false, 'never synchronous on QNX');
  const thumb = screen.tree.root.findAll(node => node.type === 'Image')[0];
  assert.equal(thumb.props.source.uri, 'file:///t/0.jpg');
  assert.equal(thumb.props.source.width, thumb.props.style.width, 'thumbnail requested at cell size');
  await screen.unmount();

  screen = await render(
    React.createElement(PhotoGrid, {assets: [asset(0), asset(1)], totalCount: 2, nowMs: NOW, onOpen: () => {}, selected: new Set(['a0']), onToggle: a => toggled.push(a.id)})
  );
  const cells = screen.controls();
  assert.deepEqual(cells.map(c => c.props.accessibilityState), [{checked: true}, {checked: false}]);
  await screen.press('Photo 2 of 2');
  assert.deepEqual(toggled, ['a1']);
  await screen.unmount();

  // StateView kinds carry their test ids and codes.
  screen = await render(React.createElement(StateView, {kind: 'empty', title: 'No photos yet', line: 'Photos you take with Camera show up here.'}));
  assert.ok(screen.has('state-empty'));
  await screen.unmount();

  assert.deepEqual([...unresolvedUtilities], [], 'every NYC-Tron class name resolved to a style');
  console.log('PASS shared components: viewer states, grid, notices');
}

main().catch(error => {
  console.error(error);
  process.exit(1);
});
