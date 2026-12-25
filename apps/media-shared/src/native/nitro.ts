// How the Camera and Photos apps reach Nitro HybridObjects. Every API has
// exactly one module in this folder (media-library.ts, photo-editor.ts,
// media-input.ts, r1-camera-status.ts, vision-camera.ts). Screens and stores
// import those modules only, so when another lane registers the real class
// nothing above this folder changes.

/** The structural part of a Nitro HybridObject that the apps rely on. */
export interface HybridObjectLike {
  readonly name?: string;
  dispose?(): void;
}

/** What `globalThis.NitroModulesProxy` offers once the host installed Nitro. */
interface NitroProxy {
  hasHybridClass(name: string): boolean;
  getHybridClass<T>(name: string): new () => T;
}

/** Why a native object could not be created. */
export type UnavailableReason =
  /** The host did not install Nitro Modules into this JS runtime. */
  | 'nitro-not-installed'
  /** Nitro is installed, but no class of this name is registered. */
  | 'class-not-registered'
  /** The class exists and its constructor threw. */
  | 'construction-failed';

/** A native object, or the stable code saying why there is none. */
export type Native<T> =
  | {readonly available: true; readonly object: T}
  | {readonly available: false; readonly reason: UnavailableReason; readonly code: string};

/**
 * Creates the HybridObject registered as `hybridName`. `api` prefixes the
 * stable code, for example `media-library/class-not-registered`.
 *
 * The Nitro package throws when imported before the host installs Nitro, so
 * this reads the proxy the native runtime publishes on `globalThis`.
 */
export function createNativeObject<T>(api: string, hybridName: string): Native<T> {
  const proxy = (globalThis as {NitroModulesProxy?: NitroProxy}).NitroModulesProxy;
  if (proxy == null) return unavailable(api, 'nitro-not-installed');
  if (!proxy.hasHybridClass(hybridName)) return unavailable(api, 'class-not-registered');
  try {
    const Class = proxy.getHybridClass<T>(hybridName);
    return {available: true, object: new Class()};
  } catch {
    return unavailable(api, 'construction-failed');
  }
}

function unavailable<T>(api: string, reason: UnavailableReason): Native<T> {
  return {available: false, reason, code: `${api}/${reason}`};
}

/** A listener handle as Nitro returns it. `remove` is idempotent natively. */
export interface ListenerSubscription {
  remove(): void;
}

/**
 * The member name Nitro puts in front of an error thrown by a sync call
 * (react-native-nitro-modules `HybridFunction.hpp`: `funcName + ": " + what()`).
 * Nitro .145 writes `Type.method(...)` for methods and `Type.property` for
 * getters, and `Type` can itself be a dotted key such as `camera.CameraFactory`.
 * A bare `name: ` prefix is accepted too. It never contains a `/`, so it
 * cannot swallow the code that follows.
 */
const NITRO_MEMBER_PREFIX = String.raw`(?:[\w.$]+(?:\(\.\.\.\))?: )?`;
const LEADING_CODE = new RegExp(`^${NITRO_MEMBER_PREFIX}([a-z0-9-]+\\/[a-z0-9-]+)`);

/**
 * The stable code at the start of a rejected native call's message
 * (`r1/too-hot: board at 54 C`), when it is one of `known`; else `fallback`.
 * Native code puts the code first so JS never parses prose. Sync calls arrive
 * with Nitro's member prefix, as in
 * `CameraFactory.cameraPermissionStatus: camera/backend-unavailable: ...`.
 */
export function codeOf<const T extends string>(error: unknown, known: readonly T[], fallback: T): T {
  const message = error instanceof Error ? error.message : typeof error === 'string' ? error : '';
  const prefix = LEADING_CODE.exec(message)?.[1];
  return prefix !== undefined && (known as readonly string[]).includes(prefix) ? (prefix as T) : fallback;
}

const created = new Map<string, {proxy: unknown; native: Native<unknown>}>();

/**
 * One object per hybrid class for the life of the process. A failed lookup
 * is retried on the next call, and a new Nitro install (a different proxy)
 * gets a new object, so nothing holds an object from a torn-down runtime.
 */
export function sharedNativeObject<T>(api: string, hybridName: string): Native<T> {
  const proxy = (globalThis as {NitroModulesProxy?: unknown}).NitroModulesProxy;
  const known = created.get(hybridName);
  if (known && known.native.available && known.proxy === proxy) return known.native as Native<T>;
  const native = createNativeObject<T>(api, hybridName);
  created.set(hybridName, {proxy, native});
  return native;
}
