// Camera through the real Expo Router: no native objects (every route names
// the missing piece), then VisionCamera, MediaLibrary and R1 doubles for
// starting, ready, taking a photo, saved, the timer, R1 heat, offline.
const assert = require('node:assert/strict');
const {installNative, mountApp, router, shared, uninstallNative} = require('../../media-shared/tests/loader.cjs');

const {copy} = shared('src/ui/copy.ts');
const {useNotice} = shared('src/stores/notice.ts');
const {unresolvedUtilities} = shared('src/tron/utilities.ts');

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
      return {totalBytes: 8e9, freeBytes: 2_500_000_000, libraryBytes: 1e8};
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
    createCameraSession() {
      return {
        configure: async c => {
          log.push('configure:' + c[0].input.position);
          return [];
        },
        start: async () => log.push('start'),
        stop: async () => log.push('stop'),
      };
    }
    createPhotoOutput() {
      return {
        capturePhotoToFile: async () => {
          log.push('capture');
          const n = state.assets.length;
          state.assets.unshift({
            id: 'new' + n, kind: 'photo', widthPx: 480, heightPx: 640, createdAtMs: Date.now(),
            isFavorite: false, isTrashed: false, uri: `file:///p/new${n}.jpg`, thumbnailUri: `file:///t/new${n}.jpg`,
          });
          return {filePath: `/photos/new${n}.jpg`};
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
  installNative({'camera.CameraFactory': cameraClass(log, state), MediaLibrary: libraryClass(state)});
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
  installNative({'camera.CameraFactory': cameraClass(log, state), MediaLibrary: libraryClass(state), R1CameraStatus: r1Class(r1)});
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

  // 4. Permission refused.
  installNative({'camera.CameraFactory': cameraClass(log, {...state, permission: 'denied'}), MediaLibrary: libraryClass(state)});
  screen = await mountApp();
  await screen.act(settle);
  assert.ok(screen.texts().includes(copy.cameraErrors['permission/denied'].title));
  assert.ok(screen.texts().includes(copy.codeLabel('permission/denied')));
  await screen.unmount();

  assert.deepEqual([...unresolvedUtilities], [], 'every NYC-Tron class name resolved to a style');
  console.log('PASS Camera routes: error, starting, ready, saved, timer, R1 heat, offline, permission');
  process.exit(0);
}

// Exit on failure: timers would keep Node alive.
main().catch(error => {
  console.error(error);
  process.exit(1);
});
