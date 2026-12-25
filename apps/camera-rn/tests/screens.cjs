// Camera through the real Expo Router: no native objects (every route names
// the missing piece), then VisionCamera, MediaLibrary and R1 doubles for
// starting, ready, taking a photo, saved, the timer, R1 heat, offline.
const assert = require('node:assert/strict');
const {installNative, mountApp, router, shared, uninstallNative} = require('../../media-shared/tests/loader.cjs');

const {copy} = shared('src/ui/copy.ts');
const {HYBRID_KEYS} = shared('src/native/hybrid-keys.ts');
const {useNotice} = shared('src/stores/notice.ts');
const {unresolvedUtilities} = shared('src/tron/utilities.ts');
const {useTimer} = require('../../media-shared/tests/loader.cjs').app('src/timer.ts');

const NOW = Date.now();
const settle = () => new Promise(setImmediate);
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));

function libraryClass(state) {
  return class MediaLibrary {
    async queryAssets(q) {
      if (state.fail) throw new Error(state.fail);
      const pool = state.assets.filter(a => a.isTrashed === q.inTrash);
      return {assets: pool, totalCount: pool.length};
    }
    async getCapacity() {
      if (state.fail) throw new Error(state.fail);
      return state.capacity ?? {totalBytes: 8e9, freeBytes: 2_500_000_000, libraryBytes: 1e8};
    }
    async deletePermanently(ids) {
      state.deleted = ids;
      state.assets = state.assets.filter(a => !ids.includes(a.id));
    }
    addOnChangedListener() {
      return {remove() {}};
    }
  };
}

function cameraClass(log, state) {
  return class CameraFactory {
    get cameraPermissionStatus() {
      return state.permission ?? 'authorized';
    }
    async requestCameraPermission() {
      return false;
    }
    async createDeviceFactory() {
      return {cameraDevices: [], getDefaultCamera: position => ({id: position, position})};
    }
    async createCameraSession() {
      return {
        configure: async c => {
          log.push('configure:' + c[0].input.position);
          return [];
        },
        start: async () => log.push('start'),
        stop: async () => log.push('stop'),
      };
    }
    createPhotoOutput(options) {
      // JSI cannot convert a PhotoOutputOptions without its required fields.
      if (options?.targetResolution === undefined || options.containerFormat === undefined || options.quality === undefined || options.qualityPrioritization === undefined)
        throw new Error('CameraFactory.createPhotoOutput(...): missing PhotoOutputOptions fields');
      return {
        capturePhotoToFile: async () => {
          log.push('capture');
          if (state.captureFails) throw new Error(state.captureFails);
          const n = state.assets.length;
          state.assets.unshift({
            id: 'new' + n, kind: 'photo', widthPx: 480, heightPx: 640, createdAtMs: Date.now(),
            isFavorite: false, isTrashed: false, uri: `file:///p/new${n}.jpg`, thumbnailUri: `file:///t/new${n}.jpg`,
          });
          return {
            filePath: `/photos/new${n}.jpg`, width: 360, height: 480, orientation: 'up', isMirrored: false,
            timestamp: Date.now() / 1000, isRawPhoto: false, containerFormat: 'jpeg',
          };
        },
      };
    }
  };
}

function r1Class(r1) {
  return class R1CameraStatus {
    get isR1() {
      return true;
    }
    getSnapshot() {
      return r1.snapshot;
    }
    addOnChangedListener(listener) {
      r1.listener = listener;
      return {remove: () => (r1.listener = undefined)};
    }
  };
}

const shutter = screen => screen.tree.root.findAll(n => typeof n.props.testID === 'string' && n.props.testID.startsWith('shutter-') && typeof n.type === 'string')[0];

async function main() {
  // 1. No native objects.
  uninstallNative();
  let screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.has('camera-error'), screen.texts().join(' | '));
  assert.ok(screen.texts().includes(copy.cameraMissing.title));
  assert.ok(screen.texts().includes(copy.codeLabel('vision-camera/nitro-not-installed')));
  assert.equal(shutter(screen).props.testID, 'shutter-unavailable');
  assert.ok(screen.labels().includes(copy.camera.noPhotos), 'empty thumbnail slot');
  await screen.act(async () => {
    router.push('/settings');
    await settle();
  });
  assert.ok(screen.has('storage-error'));
  assert.ok(screen.texts().some(t => t.includes(copy.codeLabel('media-library/nitro-not-installed'))));
  assert.ok(screen.texts().includes(copy.settings.notSaved));
  await screen.act(async () => {
    router.push('/photo/a1');
    await settle();
  });
  assert.ok(screen.has('state-error'));
  await screen.unmount();

  // 2. A working camera and an empty library: ready, then a photo is taken and saved.
  const log = [];
  const state = {assets: []};
  installNative({[HYBRID_KEYS.cameraFactory]: cameraClass(log, state), [HYBRID_KEYS.mediaLibrary]: libraryClass(state)});
  screen = await mountApp();
  await screen.act(settle);
  assert.equal(shutter(screen).props.testID, 'shutter-ready');
  assert.ok(screen.texts().includes(copy.camera.readyTap));
  assert.ok(screen.has('camera-no-photos'));
  for (const control of screen.controls()) {
    const style = screen.styleOf(control);
    assert.ok(Math.max(style.minHeight ?? 0, style.height ?? 0) >= 80, `"${control.props.accessibilityLabel}" is at least 80 high`);
  }
  await screen.press(copy.camera.takePhoto);
  await screen.act(settle);
  assert.equal(log.filter(x => x === 'capture').length, 1);
  assert.ok(screen.has('notice-success'));
  assert.ok(screen.texts().includes(copy.camera.saved));
  assert.ok(screen.texts().includes(copy.camera.lastPhoto), 'last photo, labelled');
  const last = screen.tree.root.findAll(n => n.type === 'Image' && n.props.accessibilityLabel === copy.camera.lastPhotoLabel)[0];
  assert.equal(last.props.source.uri, 'file:///p/new0.jpg');
  // View opens the saved photo in the viewer.
  await screen.press(copy.editor.view);
  await screen.act(settle);
  assert.ok(screen.tree.root.findAll(n => n.type === 'Image' && n.props.source?.uri === 'file:///p/new0.jpg').length > 0);
  assert.ok(log.includes('stop'), 'leaving the viewfinder stops the session');
  await screen.act(async () => {
    router.back();
    await settle();
  });
  useNotice.getState().clear();

  // Front/Back reopens on the other side.
  await screen.press(copy.camera.front);
  await screen.act(settle);
  assert.equal(log.filter(x => x.startsWith('configure:')).at(-1), 'configure:front');

  // Timer: 3 s counts down on the shutter, then takes the photo.
  await screen.press(copy.camera.settings);
  await screen.act(settle);
  await screen.press(copy.settings.timerSeconds(3));
  assert.ok(screen.texts().includes(copy.settings.storageFree('2.5 GB')) || screen.has('storage-ready'));
  await screen.act(async () => {
    router.back();
    await settle();
  });
  await screen.act(settle);
  await screen.press(copy.camera.takePhoto);
  assert.equal(shutter(screen).props.testID, 'shutter-timer');
  assert.ok(screen.labels().includes(copy.camera.cancelTimer(3)));
  await screen.act(() => sleep(3200));
  await screen.act(settle);
  assert.equal(log.filter(x => x === 'capture').length, 2, 'the timer took the photo');
  // Pressing during the countdown cancels it.
  await screen.press(copy.camera.takePhoto);
  await screen.press(copy.camera.cancelTimer(3).split(',')[0]);
  await screen.act(() => sleep(3200));
  assert.equal(log.filter(x => x === 'capture').length, 2, 'a cancelled timer takes nothing');
  useNotice.getState().clear();
  await screen.unmount();

  // 3. R1 too hot: blocked with the code, no Try again; clears on its own.
  const r1 = {snapshot: {state: 'too-hot', facing: 'parked', channelGeneration: 1}};
  state.fail = 'library/unreachable: daemon down';
  installNative({[HYBRID_KEYS.cameraFactory]: cameraClass(log, state), [HYBRID_KEYS.mediaLibrary]: libraryClass(state), [HYBRID_KEYS.r1CameraStatus]: r1Class(r1)});
  screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.texts().includes(copy.cameraErrors['r1/too-hot'].title));
  assert.ok(screen.texts().includes(copy.codeLabel('r1/too-hot')));
  assert.ok(!screen.labels().includes(copy.tryAgain), 'heat clears by itself');
  // Offline library: photos still save, the line says the thumbnail cannot update.
  assert.ok(screen.has('library-offline'));
  await screen.act(async () => {
    r1.snapshot = {...r1.snapshot, state: 'ready'};
    r1.listener(r1.snapshot);
  });
  assert.equal(shutter(screen).props.testID, 'shutter-ready');
  await screen.unmount();

  // 5. R1 storage: the count in neutral words, the low hint, then the full state.
  {
    useTimer.getState().setSeconds(0);
    const r1ok = {snapshot: {state: 'ready', facing: 'parked', channelGeneration: 1}};
    const photo = (n, extra = {}) => ({
      id: 's' + n, kind: 'photo', widthPx: 360, heightPx: 480, createdAtMs: NOW - n * 60_000,
      isFavorite: false, isTrashed: false, uri: `file:///p/s${n}.jpg`, thumbnailUri: `file:///t/s${n}.jpg`, ...extra,
    });
    const store = {
      assets: [photo(1), photo(2), photo(3, {isTrashed: true, trashExpiresAtMs: NOW + 20 * 86_400_000})],
      // Three photos use 210,000 bytes: 70,000 each, so 2,800,000 free is about 40 photos.
      capacity: {totalBytes: 11 * 1024 * 1024, freeBytes: 2_800_000, libraryBytes: 210_000},
    };
    const R1Log = [];
    installNative({[HYBRID_KEYS.cameraFactory]: cameraClass(R1Log, store), [HYBRID_KEYS.mediaLibrary]: libraryClass(store), [HYBRID_KEYS.r1CameraStatus]: r1Class(r1ok)});
    screen = await mountApp();
    await screen.act(settle);
    assert.ok(screen.has('capacity'), screen.texts().join(' | '));
    assert.ok(screen.texts().includes('About 40 photos left'), screen.texts().join(' | '));
    const neutral = screen.tree.root.find(n => n.props.testID === 'capacity' && n.type === 'Text');
    const {colors} = shared('src/ui/theme.ts');
    void colors;
    assert.notEqual(screen.styleOf(neutral).color, undefined);
    const mutedColor = screen.styleOf(neutral).color;
    await screen.unmount();

    // Near full: 12 photos left suggests deleting some, still in the muted colour.
    store.capacity = {...store.capacity, freeBytes: 840_000};
    screen = await mountApp();
    await screen.act(settle);
    assert.ok(screen.has('capacity-low'));
    assert.ok(screen.texts().includes('About 12 photos left. Delete some to make room.'));
    const low = screen.tree.root.find(n => n.props.testID === 'capacity-low' && n.type === 'Text');
    assert.equal(screen.styleOf(low).color, mutedColor, 'near full is not red');
    assert.equal(shutter(screen).props.testID, 'shutter-ready', 'near full still takes photos');

    // No free bytes but photos in Recently deleted: new photos replace them.
    store.capacity = {...store.capacity, freeBytes: 0};
    await screen.unmount();
    screen = await mountApp();
    await screen.act(settle);
    assert.ok(screen.texts().includes(copy.camera.replacingDeleted));

    // The store refuses: the full state, red, with both ways to make room.
    store.captureFails = 'r1/storage-full: no trashed photos left to evict';
    await screen.press(copy.camera.takePhoto);
    await screen.act(settle);
    assert.ok(screen.has('camera-full'), screen.texts().join(' | ') + ' :: ' + R1Log.slice(-4).join(','));
    assert.equal(shutter(screen).props.testID, 'shutter-full');
    assert.ok(screen.labels().includes(copy.camera.takePhotoUnavailable(copy.camera.fullShutter)));
    assert.ok(screen.texts().includes(copy.camera.fullTitle));
    assert.ok(screen.texts().includes(copy.codeLabel('r1/storage-full')));
    const title = screen.tree.root.findAll(n => n.type === 'Text' && n.children.includes(copy.camera.fullTitle))[0];
    assert.notEqual(screen.styleOf(title).color, mutedColor, 'full is the only red state');
    assert.ok(screen.labels().includes(copy.camera.deletePhotos));

    // Open Recently deleted: Delete all says the space is shared, then frees it.
    await screen.press(copy.camera.openRecentlyDeleted);
    await screen.act(settle);
    assert.ok(screen.texts().includes(copy.trash.retention));
    await screen.press(copy.actions.deleteAll);
    assert.ok(screen.texts().includes(copy.actions.deleteSharedSpaceBody));
    await screen.press(copy.actions.deleteConfirm(1));
    await screen.act(settle);
    assert.deepEqual(store.deleted, ['s3']);

    // Back on the viewfinder the camera opens again and can take a photo.
    store.captureFails = undefined;
    store.capacity = {...store.capacity, freeBytes: 2_800_000};
    await screen.act(async () => {
      router.back();
      await settle();
    });
    await screen.act(settle);
    assert.equal(shutter(screen).props.testID, 'shutter-ready');
    useNotice.getState().clear();
    await screen.unmount();
  }

  // 4. Permission refused.
  installNative({[HYBRID_KEYS.cameraFactory]: cameraClass(log, {...state, permission: 'denied'}), [HYBRID_KEYS.mediaLibrary]: libraryClass(state)});
  screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.texts().includes(copy.cameraErrors['permission/denied'].title));
  assert.ok(screen.texts().includes(copy.codeLabel('permission/denied')));
  await screen.unmount();

  // 5. VisionCamera is registered but this build links no camera source: its
  // sync getter throws with Nitro's member prefix, and the screen says so.
  installNative({
    [HYBRID_KEYS.cameraFactory]: class CameraFactory {
      get cameraPermissionStatus() {
        throw new Error('CameraFactory.cameraPermissionStatus: camera/backend-unavailable: cameraPermissionStatus needs a camera source, and this build has none');
      }
    },
    [HYBRID_KEYS.mediaLibrary]: libraryClass(state),
  });
  screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.texts().includes(copy.cameraMissing.title), screen.texts().join(' | '));
  assert.ok(!screen.texts().includes(copy.cameraErrors['session/start-failed'].title));
  assert.ok(screen.texts().includes(copy.codeLabel('camera/backend-unavailable')));
  assert.equal(shutter(screen).props.testID, 'shutter-unavailable');
  await screen.unmount();

  assert.deepEqual([...unresolvedUtilities], [], 'every NYC-Tron class name resolved to a style');
  console.log('PASS Camera routes: error, starting, ready, saved, timer, R1 heat, offline, R1 near full and full, permission, no camera source');
  process.exit(0);
}

// Exit on failure: timers would keep Node alive.
main().catch(error => {
  console.error(error);
  process.exit(1);
});
