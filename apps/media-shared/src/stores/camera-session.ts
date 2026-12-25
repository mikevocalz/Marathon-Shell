// The camera session machine (out/02-native.md section 6.5), in Zustand.
// States: closed, opening, ready, moving, capturing, saving, recording,
// interrupted, unavailable, failed. Every async step carries the generation
// it started in; a result from an older generation is dropped, so closing
// or switching sides mid-capture never applies a stale state.
import {createStore, useStore} from 'zustand';
import type {Native} from '../native/nitro';
import {r1StatusIfR1} from '../native/r1-camera-status';
import type {R1CameraStatus, R1CameraStatusSnapshot} from '../native/r1-camera-status';
import {PHOTO_OUTPUT_OPTIONS, cameraCode, visionCamera} from '../native/vision-camera';
import type {CameraCode, CameraFactory, CameraPhotoOutput, CameraSession} from '../native/vision-camera';

export type Facing = 'front' | 'back';
export type InterruptionReason = 'app-background' | 'in-use-elsewhere';

/** A failure code: a session code, or the code of a missing native object. */
export type CameraFailureCode = CameraCode | `vision-camera/${string}`;

export type CameraSessionState =
  | {status: 'closed'}
  | {status: 'opening'; generation: number}
  | {status: 'ready'; generation: number}
  /** The R1 motor is turning to the requested side during a shot. */
  | {status: 'moving'; generation: number; facing: Facing}
  | {status: 'capturing'; generation: number}
  | {status: 'saving'; generation: number}
  | {status: 'recording'; generation: number; startedAtMs: number}
  | {status: 'interrupted'; generation: number; reason: InterruptionReason}
  /** Stays until conditions change: no permission, no camera, R1 too hot. */
  | {status: 'unavailable'; code: CameraFailureCode}
  /** One attempt failed; the next press can succeed. */
  | {status: 'failed'; code: CameraFailureCode};

export interface CameraSessionStore {
  state: CameraSessionState;
  facing: Facing;
  r1?: R1CameraStatusSnapshot;
  /** The file of the newest photo this session saved. */
  lastCapture?: {filePath: string; atMs: number};
  open: () => Promise<void>;
  close: () => Promise<void>;
  setFacing: (facing: Facing) => Promise<void>;
  takePhoto: () => Promise<void>;
  interrupt: (reason: InterruptionReason) => Promise<void>;
  fail: (code: CameraFailureCode) => void;
  setR1Snapshot: (snapshot: R1CameraStatusSnapshot) => void;
}

export interface CameraSessionDeps {
  camera: () => Native<CameraFactory>;
  r1: () => R1CameraStatus | undefined;
  now: () => number;
}

const R1_BLOCKING: Partial<Record<R1CameraStatusSnapshot['state'], CameraCode>> = {
  'too-hot': 'r1/too-hot',
  'too-cold': 'r1/too-cold',
  quarantined: 'r1/quarantined',
};

const isR1Code = (code: string) => code.startsWith('r1/');

/** Codes that hold until the build or the store changes, so they block like heat instead of failing one attempt. */
const LASTING_CODES: readonly CameraCode[] = ['camera/backend-unavailable', 'camera/frame-processors-unsupported', 'r1/storage-full'];
const failure = (code: CameraCode): CameraSessionState =>
  LASTING_CODES.includes(code) ? {status: 'unavailable', code} : {status: 'failed', code};

export function createCameraSessionStore(deps: CameraSessionDeps) {
  let session: CameraSession | undefined;
  let photoOutput: CameraPhotoOutput | undefined;
  let r1Subscription: {remove(): void} | undefined;
  let generation = 0;
  const current = (g: number) => g === generation;

  const stopSession = async () => {
    const s = session;
    session = undefined;
    photoOutput = undefined;
    // stop() is idempotent natively; a failure here leaves nothing to undo.
    await s?.stop().catch(() => undefined);
  };

  const store = createStore<CameraSessionStore>()((set, get) => ({
    state: {status: 'closed'},
    facing: 'back',

    open: async () => {
      const g = ++generation;
      set({state: {status: 'opening', generation: g}});
      await stopSession();
      if (!current(g)) return;
      const r1 = deps.r1();
      if (r1 !== undefined && r1Subscription === undefined) {
        get().setR1Snapshot(r1.getSnapshot());
        r1Subscription = r1.addOnChangedListener(snapshot => get().setR1Snapshot(snapshot));
      }
      const camera = deps.camera();
      if (!camera.available) {
        set({state: {status: 'unavailable', code: camera.code as CameraFailureCode}});
        return;
      }
      const factory = camera.object;
      let next: CameraSession | undefined;
      try {
        if (factory.cameraPermissionStatus !== 'authorized' && !(await factory.requestCameraPermission())) {
          if (current(g)) set({state: {status: 'unavailable', code: 'permission/denied'}});
          return;
        }
        const devices = await factory.createDeviceFactory();
        if (!current(g)) return;
        const device = devices.getDefaultCamera(get().facing);
        if (device === undefined) {
          set({state: {status: 'unavailable', code: 'device/none'}});
          return;
        }
        next = await factory.createCameraSession(false);
        if (!current(g)) return; // nothing is configured or started yet
        const output = factory.createPhotoOutput(PHOTO_OUTPUT_OPTIONS);
        await next.configure([{input: device, outputs: [{output, mirrorMode: 'auto'}], constraints: []}]);
        await next.start();
        if (!current(g)) {
          await next.stop().catch(() => undefined);
          return;
        }
        session = next;
        photoOutput = output;
        const blocked = get().r1 && R1_BLOCKING[get().r1!.state];
        set({state: blocked ? {status: 'unavailable', code: blocked} : {status: 'ready', generation: g}});
      } catch (error) {
        // A session that configured but failed to start still holds the device.
        await next?.stop().catch(() => undefined);
        if (current(g)) set({state: failure(cameraCode(error, 'session/start-failed'))});
      }
    },

    close: async () => {
      ++generation;
      r1Subscription?.remove();
      r1Subscription = undefined;
      set({state: {status: 'closed'}});
      await stopSession();
    },

    setFacing: async facing => {
      // Not during a shot: reopening would drop the photo being taken.
      if (facing === get().facing || isBusy(get().state)) return;
      set({facing});
      // A side switch is a new session; an open one is reopened on the new side.
      if (get().state.status !== 'closed') await get().open();
    },

    takePhoto: async () => {
      const st = get().state;
      // Only a ready session captures, so a second press while capturing or
      // saving does nothing: no duplicate photos.
      if (st.status !== 'ready' || photoOutput === undefined) return;
      const r1 = get().r1;
      const blocked = r1 && R1_BLOCKING[r1.state];
      if (blocked) {
        set({state: {status: 'unavailable', code: blocked}});
        return;
      }
      const g = st.generation;
      set({state: {status: 'capturing', generation: g}});
      try {
        const file = await photoOutput.capturePhotoToFile({}, {});
        if (!current(g)) return; // the file is written; the library shows it
        // capturePhotoToFile resolves after the file is written, so the save
        // is part of the native call and the session is ready again here.
        // An R1 block that arrived mid-shot applies now.
        const after = get().r1 && R1_BLOCKING[get().r1!.state];
        set({
          state: after ? {status: 'unavailable', code: after} : {status: 'ready', generation: g},
          lastCapture: {filePath: file.filePath, atMs: deps.now()},
        });
      } catch (error) {
        if (!current(g)) return;
        // A full R1 store stays full until photos are deleted, so it blocks like heat does.
        set({state: failure(cameraCode(error, 'capture/failed'))});
      }
    },

    interrupt: async reason => {
      if (get().state.status === 'closed') return;
      const g = ++generation;
      set({state: {status: 'interrupted', generation: g, reason}});
      await stopSession();
    },

    fail: code => set({state: {status: 'failed', code}}),

    setR1Snapshot: snapshot => {
      const st = get().state;
      set({r1: snapshot});
      const blocked = R1_BLOCKING[snapshot.state];
      if (blocked && (st.status === 'ready' || st.status === 'failed')) {
        set({state: {status: 'unavailable', code: blocked}});
        return;
      }
      if (!blocked && st.status === 'unavailable' && isR1Code(st.code) && session !== undefined) {
        set({state: {status: 'ready', generation}});
        return;
      }
      // The motor turns only during a shot; show it while it is away from the requested side.
      const want = get().facing;
      const known = snapshot.facing === 'front' || snapshot.facing === 'back';
      if (st.status === 'capturing' && known && snapshot.facing !== want) {
        set({state: {status: 'moving', generation: st.generation, facing: want}});
      } else if (st.status === 'moving' && snapshot.facing === want) {
        set({state: {status: 'capturing', generation: st.generation}});
      }
    },
  }));
  return store;
}

export const cameraSessionStore = createCameraSessionStore({
  camera: visionCamera,
  r1: r1StatusIfR1,
  now: () => Date.now(),
});

export function useCameraSession<T>(selector: (store: CameraSessionStore) => T): T {
  return useStore(cameraSessionStore, selector);
}

/** True while a shot is in flight, including the motor turn and the save. */
export function isBusy(state: CameraSessionState): boolean {
  return state.status === 'capturing' || state.status === 'moving' || state.status === 'saving';
}
