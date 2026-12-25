// The camera session machine, without React: every state and transition in
// out/02-native.md section 6.5, the stable failure codes, generation
// dropping and the R1 status rules.
const assert = require('node:assert/strict');
const {shared} = require('./loader.cjs');

const {createCameraSessionStore, isBusy} = shared('src/stores/camera-session.ts');
const {CAMERA_CODES, PHOTO_OUTPUT_OPTIONS} = shared('src/native/vision-camera.ts');
const {cameraMessage, copy} = shared('src/ui/copy.ts');

const deferred = () => {
  let resolve, reject;
  const promise = new Promise((res, rej) => {
    resolve = res;
    reject = rej;
  });
  return {promise, resolve, reject};
};
const tick = () => new Promise(setImmediate);

/** What VisionCamera's `capturePhotoToFile` resolves with (`PhotoFile`, Nitro .145 spec). */
const photoFile = filePath => ({
  filePath, width: 360, height: 480, orientation: 'up', isMirrored: false,
  timestamp: 1.5, isRawPhoto: false, containerFormat: 'jpeg',
});

/** The JSI conversion of `PhotoOutputOptions`: every required field present, with the spec's types. */
function convertPhotoOutputOptions(options) {
  const {targetResolution: r, containerFormat, quality, qualityPrioritization} = options ?? {};
  if (typeof r?.width !== 'number' || typeof r?.height !== 'number') throw new Error('CameraFactory.createPhotoOutput(...): Value is not a Size (targetResolution)');
  if (!['jpeg', 'heic', 'dng', 'native'].includes(containerFormat)) throw new Error('CameraFactory.createPhotoOutput(...): Invalid TargetPhotoContainerFormat');
  if (typeof quality !== 'number' || quality < 0 || quality > 1) throw new Error('CameraFactory.createPhotoOutput(...): quality must be 0..1');
  if (!['speed', 'balanced', 'quality'].includes(qualityPrioritization)) throw new Error('CameraFactory.createPhotoOutput(...): Invalid QualityPrioritization');
}

/**
 * A VisionCamera double with the Nitro .145 shapes: `createCameraSession`
 * resolves a Promise, `createPhotoOutput` converts its options the way JSI
 * does, `getDefaultCamera` takes a `TargetCameraPosition`. It records calls
 * and lets the test settle each capture. `permissionThrows` makes the
 * permission getter throw the way a Nitro sync call does.
 */
function fakeCamera({permission = 'authorized', grant = true, devices = ['back', 'front'], startError, permissionThrows} = {}) {
  const log = [];
  const captures = [];
  const factory = {
    get cameraPermissionStatus() {
      if (permissionThrows) throw new Error(permissionThrows);
      return permission;
    },
    requestCameraPermission: async () => {
      log.push('request-permission');
      return grant;
    },
    createDeviceFactory: async () => ({
      cameraDevices: devices.map(position => ({id: position, position})),
      getDefaultCamera: position => {
        if (!['front', 'back', 'external'].includes(position)) throw new Error(`CameraDeviceFactory.getDefaultCamera(...): Invalid TargetCameraPosition ${position}`);
        return devices.includes(position) ? {id: position, position} : undefined;
      },
    }),
    createCameraSession: async () => ({
      configure: async connections => {
        log.push('configure:' + connections[0].input.position);
        return [];
      },
      start: async () => {
        if (startError) throw new Error(startError);
        log.push('start');
      },
      stop: async () => {
        log.push('stop');
      },
    }),
    createPhotoOutput: options => {
      convertPhotoOutputOptions(options);
      factory.photoOutputOptions = options;
      return {
      capturePhotoToFile: () => {
        log.push('capture');
        const d = deferred();
        captures.push(d);
        return d.promise;
      },
      };
    },
  };
  return {factory, log, captures};
}

/** An R1 status double. */
function fakeR1(initial) {
  let listener;
  let snapshot = {state: 'ready', facing: 'parked', channelGeneration: 1, ...initial};
  return {
    isR1: true,
    getSnapshot: () => snapshot,
    addOnChangedListener: l => {
      listener = l;
      return {remove: () => (listener = undefined)};
    },
    emit(change) {
      snapshot = {...snapshot, ...change};
      listener?.(snapshot);
    },
    get listening() {
      return listener !== undefined;
    },
  };
}

const make = ({camera, r1} = {}) =>
  createCameraSessionStore({
    camera: () => (camera ? {available: true, object: camera.factory} : {available: false, reason: 'class-not-registered', code: 'vision-camera/class-not-registered'}),
    r1: () => r1,
    now: () => 1_000,
  });

async function main() {
  // No VisionCamera class: unavailable with the missing object's stable code.
  {
    const store = make();
    await store.getState().open();
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'vision-camera/class-not-registered'});
  }

  // closed -> opening -> ready, back camera by default.
  {
    const camera = fakeCamera();
    const store = make({camera});
    assert.deepEqual(store.getState().state, {status: 'closed'});
    const opening = store.getState().open();
    assert.equal(store.getState().state.status, 'opening');
    await opening;
    assert.deepEqual(store.getState().state, {status: 'ready', generation: 1});
    assert.deepEqual(camera.log, ['configure:back', 'start']);

    // ready -> capturing -> ready with the file; a second press while capturing does nothing.
    const shot = store.getState().takePhoto();
    assert.equal(store.getState().state.status, 'capturing');
    assert.equal(isBusy(store.getState().state), true);
    await store.getState().takePhoto();
    assert.equal(camera.captures.length, 1, 'a press while capturing takes no second photo');
    camera.captures[0].resolve(photoFile('/photos/IMG_1.jpg'));
    await shot;
    assert.deepEqual(store.getState().state, {status: 'ready', generation: 1});
    assert.deepEqual(store.getState().lastCapture, {filePath: '/photos/IMG_1.jpg', atMs: 1_000});

    // A failed capture is `failed` with the native code; the session is still open.
    const bad = store.getState().takePhoto();
    camera.captures[1].reject(new Error('storage/full: 12 MB free'));
    await bad;
    assert.deepEqual(store.getState().state, {status: 'failed', code: 'storage/full'});
    // A full R1 store blocks until photos are deleted; the next open() clears it.
    store.setState({state: {status: 'ready', generation: 1}});
    const full = store.getState().takePhoto();
    camera.captures[camera.captures.length - 1].reject(new Error('r1/storage-full: no trashed photos to evict'));
    await full;
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'r1/storage-full'});
    await store.getState().takePhoto();
    assert.equal(camera.captures.length, 3, 'no capture while full');
    // A message without a known code falls back to capture/failed.
    store.setState({state: {status: 'ready', generation: 1}});
    const odd = store.getState().takePhoto();
    camera.captures[3].reject(new Error('something else'));
    await odd;
    assert.deepEqual(store.getState().state, {status: 'failed', code: 'capture/failed'});

    // Switching sides reopens on the other device.
    await store.getState().setFacing('front');
    assert.equal(store.getState().facing, 'front');
    assert.deepEqual(store.getState().state, {status: 'ready', generation: 2});
    assert.deepEqual(camera.log.slice(-3), ['stop', 'configure:front', 'start']);

    // Closing mid-capture drops the late result; the session stops.
    const late = store.getState().takePhoto();
    await store.getState().close();
    assert.deepEqual(store.getState().state, {status: 'closed'});
    camera.captures.at(-1).resolve(photoFile('/photos/IMG_late.jpg'));
    await late;
    assert.deepEqual(store.getState().state, {status: 'closed'}, 'a late capture does not reopen the state');
    assert.equal(camera.log.at(-1), 'stop');
    // Closing twice is safe.
    await store.getState().close();
  }

  // Permission: not asked and refused -> unavailable permission/denied; asked first.
  {
    const camera = fakeCamera({permission: 'not-determined', grant: false});
    const store = make({camera});
    await store.getState().open();
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'permission/denied'});
    assert.deepEqual(camera.log, ['request-permission']);
  }

  // No camera on the requested side -> device/none.
  {
    const store = make({camera: fakeCamera({devices: []})});
    await store.getState().open();
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'device/none'});
  }

  // start() rejecting with a known code keeps it; otherwise session/start-failed.
  {
    const busy = make({camera: fakeCamera({startError: 'device/busy: held by pid 812'})});
    await busy.getState().open();
    assert.deepEqual(busy.getState().state, {status: 'failed', code: 'device/busy'});
    const oddCamera = fakeCamera({startError: 'boom'});
    const odd = make({camera: oddCamera});
    await odd.getState().open();
    assert.deepEqual(odd.getState().state, {status: 'failed', code: 'session/start-failed'});
    assert.equal(oddCamera.log.at(-1), 'stop', 'a session that failed to start is stopped');
  }

  // Two opens in a row: only the newest generation lands.
  {
    const store = make({camera: fakeCamera()});
    const first = store.getState().open();
    const second = store.getState().open();
    await Promise.all([first, second]);
    assert.deepEqual(store.getState().state, {status: 'ready', generation: 2});
  }

  // interrupted: leaving the app stops the session; open() resumes.
  {
    const camera = fakeCamera();
    const store = make({camera});
    await store.getState().open();
    await store.getState().interrupt('app-background');
    assert.equal(store.getState().state.status, 'interrupted');
    assert.equal(store.getState().state.reason, 'app-background');
    assert.equal(camera.log.at(-1), 'stop');
    await store.getState().open();
    assert.equal(store.getState().state.status, 'ready');
  }

  // R1: too hot blocks and clears by itself; quarantined blocks; the motor turn shows as moving.
  {
    const camera = fakeCamera();
    const r1 = fakeR1({state: 'too-hot'});
    const store = make({camera, r1});
    await store.getState().open();
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'r1/too-hot'});
    assert.equal(r1.listening, true);
    r1.emit({state: 'ready'});
    assert.equal(store.getState().state.status, 'ready', 'cooling down clears the block');

    const shot = store.getState().takePhoto();
    r1.emit({facing: 'front'});
    assert.deepEqual(store.getState().state, {status: 'moving', generation: 1, facing: 'back'});
    r1.emit({facing: 'back'});
    assert.equal(store.getState().state.status, 'capturing');
    camera.captures[0].resolve(photoFile('/r1/1.jpg'));
    await shot;
    assert.equal(store.getState().state.status, 'ready');

    // Too hot during a shot: the block applies once the photo is saved.
    const hot = store.getState().takePhoto();
    r1.emit({state: 'too-hot'});
    assert.equal(store.getState().state.status, 'capturing');
    camera.captures[1].resolve(photoFile('/r1/2.jpg'));
    await hot;
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'r1/too-hot'});
    r1.emit({state: 'ready'});
    assert.equal(store.getState().state.status, 'ready');

    r1.emit({state: 'quarantined'});
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'r1/quarantined'});
    await store.getState().takePhoto();
    assert.equal(camera.captures.length, 2, 'no capture while quarantined');
    r1.emit({state: 'too-cold'});
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'r1/quarantined'}, 'stays until the condition clears');

    await store.getState().close();
    assert.equal(r1.listening, false, 'closing removes the R1 listener');
  }

  // Nitro .145 boundary (react-native-qnx #334, VisionCamera specs at bdd57f58).
  {
    // createCameraSession resolves a Promise; the photo output gets the R1 storage decision.
    const camera = fakeCamera();
    const store = make({camera});
    await store.getState().open();
    assert.deepEqual(store.getState().state, {status: 'ready', generation: 1}, 'an async createCameraSession is awaited');
    assert.deepEqual(camera.factory.photoOutputOptions, {
      targetResolution: {width: 360, height: 480},
      containerFormat: 'jpeg',
      quality: 0.85,
      qualityPrioritization: 'balanced',
    });
    assert.strictEqual(camera.factory.photoOutputOptions, PHOTO_OUTPUT_OPTIONS);
    // getDefaultCamera gets a TargetCameraPosition on both sides (the double throws otherwise).
    await store.getState().setFacing('front');
    assert.deepEqual(store.getState().state, {status: 'ready', generation: 2});
    // capturePhotoToFile resolves a PhotoFile; the file path is what the session keeps.
    const shot = store.getState().takePhoto();
    camera.captures[0].resolve(photoFile('/photos/IMG_2.jpg'));
    await shot;
    assert.deepEqual(store.getState().lastCapture, {filePath: '/photos/IMG_2.jpg', atMs: 1_000});
    await store.getState().close();
  }
  {
    // A build with no camera source: the sync getter throws with Nitro's member prefix.
    const store = make({camera: fakeCamera({permissionThrows: 'CameraFactory.cameraPermissionStatus: camera/backend-unavailable: cameraPermissionStatus needs a camera source, and this build has none'})});
    await store.getState().open();
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'camera/backend-unavailable'});
    const {title, line} = cameraMessage('camera/backend-unavailable');
    assert.deepEqual({title, line}, copy.cameraMissing, 'says the camera is not part of this build');
    assert.notEqual(title, copy.cameraErrors['session/start-failed'].title);
  }
  {
    // Rejected async calls carry no prefix; both QNX codes are known and lasting.
    const store = make({camera: fakeCamera({startError: 'camera/frame-processors-unsupported: createFrameOutput is not available on QNX'})});
    await store.getState().open();
    assert.deepEqual(store.getState().state, {status: 'unavailable', code: 'camera/frame-processors-unsupported'});
    assert.deepEqual(cameraMessage('camera/frame-processors-unsupported'), copy.cameraMissing);
    for (const code of ['camera/backend-unavailable', 'camera/frame-processors-unsupported']) assert.ok(CAMERA_CODES.includes(code), code);
  }

  // fail() records any stable code.
  {
    const store = make();
    store.getState().fail('r1/timeout');
    assert.deepEqual(store.getState().state, {status: 'failed', code: 'r1/timeout'});
  }

  await tick();
  console.log('PASS camera session machine');
}

main().catch(error => {
  console.error(error);
  process.exit(1);
});
