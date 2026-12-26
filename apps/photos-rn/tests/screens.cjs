// Photos through the real Expo Router: every route with no native objects
// (the error state names the missing piece), then with MediaLibrary and
// PhotoEditor doubles for the empty, offline, default and success states.
const assert = require('node:assert/strict');
const {installNative, mountApp, router, shared, uninstallNative} = require('../../media-shared/tests/loader.cjs');

const {copy} = shared('src/ui/copy.ts');
const {HYBRID_KEYS} = shared('src/native/hybrid-keys.ts');
const {useNotice} = shared('src/stores/notice.ts');
const {unresolvedUtilities} = shared('src/tron/utilities.ts');

const NOW = Date.now();
const asset = (n, extra = {}) => ({
  id: 'a' + n, kind: 'photo', widthPx: 480, heightPx: 360, createdAtMs: NOW - n * 3_600_000,
  isFavorite: false, isTrashed: false, uri: `file:///p/${n}.jpg`, thumbnailUri: `file:///t/${n}.jpg`, ...extra,
});
const settle = () => new Promise(setImmediate);

function libraryClass(state) {
  return class MediaLibrary {
    async queryAssets(q) {
      if (state.fail) throw new Error(state.fail);
      const pool = state.assets.filter(a => a.isTrashed === q.inTrash && (!q.onlyFavorites || a.isFavorite));
      return {assets: pool, totalCount: pool.length};
    }
    async getAlbums() {
      if (state.fail) throw new Error(state.fail);
      return state.albums ?? [];
    }
    async setFavorite(ids, v) {
      for (const a of state.assets) if (ids.includes(a.id)) a.isFavorite = v;
    }
    async trash(ids) {
      for (const a of state.assets) if (ids.includes(a.id)) a.isTrashed = true;
    }
    async restore(ids) {
      for (const a of state.assets) if (ids.includes(a.id)) a.isTrashed = false;
    }
    async deletePermanently(ids) {
      state.deleted = ids;
      state.assets = state.assets.filter(a => !ids.includes(a.id));
    }
    async getCapacity() {
      return {totalBytes: 1, freeBytes: 1, libraryBytes: 0};
    }
    addOnChangedListener() {
      return {remove() {}};
    }
  };
}

async function visit(screen, route) {
  await screen.act(async () => {
    router.push(route);
    await settle();
  });
  await screen.act(settle);
}

function assertTargets(screen, route) {
  for (const control of screen.controls()) {
    const style = screen.styleOf(control);
    const height = Math.max(style.minHeight ?? 0, style.height ?? 0);
    assert.ok(height >= 80, `${route}: "${control.props.accessibilityLabel}" is ${height} high on the R1`);
  }
}

async function main() {
  // 1. No native objects: every route says what is missing, with its code.
  uninstallNative();
  let screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.has('state-error'));
  assert.ok(screen.texts().includes(copy.library.unavailableTitle));
  assert.ok(screen.texts().includes(copy.codeLabel('media-library/nitro-not-installed')));
  const routes = [
    ['/albums', copy.library.unavailableTitle, 'media-library/nitro-not-installed'],
    ['/favourites', copy.library.unavailableTitle, 'media-library/nitro-not-installed'],
    ['/trash', copy.library.unavailableTitle, 'media-library/nitro-not-installed'],
    ['/album/holiday', copy.library.unavailableTitle, 'media-library/nitro-not-installed'],
    ['/photo/a1', copy.library.unavailableTitle, 'media-library/nitro-not-installed'],
    ['/edit/a1', copy.editor.unavailableTitle, 'photo-editor/nitro-not-installed'],
  ];
  for (const [route, title, code] of routes) {
    await visit(screen, route);
    assert.ok(screen.has('state-error'), `${route} shows the error state; saw ${screen.texts().join(' | ')}`);
    assert.ok(screen.texts().includes(title), `${route} title`);
    assert.ok(screen.texts().includes(copy.codeLabel(code)), `${route} code`);
    assertTargets(screen, route);
  }
  await screen.unmount();

  // 2. Offline: the library service is not on the bus.
  const state = {assets: [], fail: 'library/unreachable: no reply'};
  installNative({[HYBRID_KEYS.mediaLibrary]: libraryClass(state)});
  screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.has('state-offline'));
  assert.ok(screen.texts().includes(copy.codeLabel('library/unreachable')));

  // 3. Empty: a working library with no photos.
  state.fail = undefined;
  await screen.press(copy.tryAgain);
  await screen.act(settle);
  assert.ok(screen.has('state-empty'));
  assert.ok(screen.texts().includes(copy.library.emptyTitle));
  await screen.unmount();

  // 4. Default and success: the grid, selection, Delete with Undo.
  state.assets = [asset(0), asset(1), asset(2, {isFavorite: true}), asset(3, {isTrashed: true, trashExpiresAtMs: NOW + 12 * 86_400_000})];
  state.albums = [{id: 'holiday', title: 'Holiday', assetCount: 2, coverThumbnailUri: 'file:///t/0.jpg'}];
  screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.texts().includes('Today'));
  assert.ok(screen.labels().some(l => l.startsWith('Photo 1 of 3')));
  assertTargets(screen, '/');
  await screen.press(copy.library.select);
  assert.ok(screen.texts().includes(copy.library.selectNone));
  await screen.press('Photo 2 of 3');
  assert.ok(screen.texts().includes(copy.library.selected(1)));
  await screen.press(copy.actions.delete);
  await screen.act(settle);
  assert.ok(screen.has('notice-success'));
  assert.ok(screen.texts().includes('Deleted 1 photo'));
  assert.ok(screen.labels().includes(copy.undo));
  assert.equal(state.assets.find(a => a.id === 'a1').isTrashed, true);
  await screen.press(copy.undo);
  await screen.act(settle);
  assert.equal(state.assets.find(a => a.id === 'a1').isTrashed, false);
  useNotice.getState().clear();

  // Albums: the fixed rows, then the library's albums.
  await visit(screen, '/albums');
  assert.ok(screen.labels().includes(copy.albums.favourites));
  assert.ok(screen.labels().includes(`${copy.albums.recentlyDeleted}, ${copy.trash.retention}`));
  assert.ok(screen.labels().includes('Holiday, 2 photos'));
  await screen.press('Holiday');
  await screen.act(settle);
  assert.ok(screen.texts().includes('Holiday'));

  // Favourites lists only favourites.
  await visit(screen, '/favourites');
  assert.ok(screen.labels().some(l => l.startsWith('Photo 1 of 1')));

  // Recently deleted: retention line, days left, Delete all behind a confirmation.
  await visit(screen, '/trash');
  assert.ok(screen.texts().includes(copy.trash.retention));
  assert.ok(screen.labels().some(l => l.endsWith('12 days')), screen.labels().join(' | '));
  await screen.press(copy.actions.deleteAll);
  assert.ok(screen.texts().includes(copy.actions.deleteAllTitle(1)));
  await screen.press(copy.actions.deleteConfirm(1));
  await screen.act(settle);
  assert.deepEqual(state.deleted, ['a3']);
  assert.ok(screen.has('state-empty'));
  useNotice.getState().clear();

  // 5. Editor: the preview file, a nudge, Save copy.
  const calls = [];
  installNative({
    [HYBRID_KEYS.mediaLibrary]: libraryClass(state),
    [HYBRID_KEYS.photoEditor]: class {
      async openSession(assetId) {
        if (assetId === 'gone') throw new Error('editor/file-missing: no such file');
        let n = 0;
        return {
          sourceAssetId: assetId, sourceWidthPx: 480, sourceHeightPx: 360,
          async renderPreviewToFile(recipe) {
            calls.push(['preview', {...recipe}]);
            return {uri: `file:///cache/preview-${++n}.jpg`};
          },
          async exportCopy(recipe) {
            calls.push(['export', {...recipe}]);
            return {assetId: 'a9', uri: 'file:///p/9.jpg'};
          },
          dispose() {
            calls.push(['dispose']);
          },
        };
      }
    },
  });
  await visit(screen, '/edit/a0');
  const preview = () => screen.tree.root.findAll(node => node.type === 'Image' && node.props.accessibilityLabel === copy.editor.previewLabel)[0];
  assert.equal(preview().props.source.uri, 'file:///cache/preview-1.jpg');
  await screen.press(copy.editor.more(copy.editor.exposure));
  await screen.act(settle);
  assert.equal(calls.at(-1)[1].exposure, 0.1);
  assert.equal(preview().props.source.uri, 'file:///cache/preview-2.jpg');
  assert.ok(screen.texts().includes('+0.1'));
  await screen.press(copy.editor.rotate);
  await screen.press(copy.editor.rotate);
  await screen.act(settle);
  assert.equal(calls.at(-1)[1].rotationQuarterTurns, 1);
  await screen.press(copy.editor.crop);
  await screen.press(copy.editor.shapeSquare);
  await screen.act(settle);
  const crop = calls.at(-1)[1].crop;
  assert.ok(Math.abs(crop.width * 480 - crop.height * 360) < 1e-6, 'square crop on the rotated photo');
  // Reset clears the crop as well as the rotation.
  await screen.press(copy.editor.rotate);
  await screen.press(copy.editor.reset);
  await screen.act(settle);
  assert.equal(calls.at(-1)[1].crop, undefined);
  assert.equal(calls.at(-1)[1].rotationQuarterTurns, 0);
  await screen.press(copy.editor.saveCopy);
  await screen.act(settle);
  assert.equal(calls.at(-1)[0], 'export');
  assert.ok(screen.texts().includes(copy.editor.saved));
  assert.ok(screen.labels().includes(copy.editor.view));
  useNotice.getState().clear();

  // Cancel with no unsaved edits leaves at once; the session is disposed.
  await screen.press(copy.editor.cancel);
  await screen.act(settle);
  assert.ok(calls.some(c => c[0] === 'dispose'));

  // A photo that is gone: the empty state with its code.
  await visit(screen, '/edit/gone');
  assert.ok(screen.has('state-empty'));
  assert.ok(screen.texts().includes(copy.codeLabel('editor/file-missing')));
  await screen.unmount();

  assert.deepEqual([...unresolvedUtilities], [], 'every NYC-Tron class name resolved to a style');
  console.log('PASS Photos routes: error, offline, empty, default, success, editor');
}

// Exit on failure: the clock and notice timers would keep Node alive.
main().catch(error => {
  console.error(error);
  process.exit(1);
});
