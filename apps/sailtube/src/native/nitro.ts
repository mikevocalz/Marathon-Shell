import type {HybridObject, NitroModules} from 'nitro-core';

/** Why a native object could not be created. */
export type UnavailableReason =
  /** The host did not install Nitro Modules into this JS runtime. */
  | 'nitro-not-installed'
  /** Nitro is installed, but the host registered no class of this name. */
  | 'class-not-registered'
  /** The class exists and its constructor threw. */
  | 'construction-failed';

/** A native object, or the reason there is none. Screens show the reason; they never substitute a stand-in. */
export type Native<T> =
  | {readonly available: true; readonly object: T}
  | {readonly available: false; readonly reason: UnavailableReason; readonly detail: string};

/**
 * Creates the HybridObject registered as `name`.
 *
 * `nitro-core` throws when it is imported before the host installs Nitro, so
 * this reads the proxy the native runtime publishes on `globalThis` and only
 * takes types from the package.
 */
export function createNativeObject<T extends HybridObject>(name: string): Native<T> {
  const proxy = (globalThis as {NitroModulesProxy?: typeof NitroModules}).NitroModulesProxy;
  if (proxy == null) {
    return {available: false, reason: 'nitro-not-installed', detail: name};
  }
  if (!proxy.hasHybridClass(name)) {
    return {available: false, reason: 'class-not-registered', detail: name};
  }
  try {
    const Class = proxy.getHybridClass<{new (): T; readonly prototype: HybridObject}>(name);
    return {available: true, object: new Class()};
  } catch (error) {
    return {
      available: false,
      reason: 'construction-failed',
      detail: error instanceof Error ? error.message : String(error),
    };
  }
}

/** One idempotent `remove` for a native listener id, as the pinned windows API builds it. */
export interface ListenerSubscription {
  remove(): void;
}

export function subscription(removeListener: (id: number) => void, id: number): ListenerSubscription {
  let removed = false;
  return {
    remove() {
      if (removed) return;
      removed = true;
      removeListener(id);
    },
  };
}

/** Narrows a string that crossed the native boundary to a known literal, or throws naming the field. */
export function oneOf<const T extends readonly string[]>(
  values: T,
  value: string,
  field: string
): T[number] {
  if (!values.includes(value)) throw new Error(`Native ${field} "${value}" is not one of ${values.join(', ')}`);
  return value;
}
