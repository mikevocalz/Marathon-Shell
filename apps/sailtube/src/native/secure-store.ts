import type {SailTubeSecureStore} from '../../native/specs/SailTubeSecureStore.nitro';
import {createNativeObject} from './nitro';
import type {Native} from './nitro';

/** The name the native Google auth object stores its refresh credential under. */
export const GOOGLE_CREDENTIAL = 'google-oauth';

/** The typed face of {@linkcode SailTubeSecureStore}: deletion only. */
export interface SecureStore {
  remove(name: string): Promise<void>;
}

/** Opens Marathon's secure credential store, or reports why this host has none. */
export function openSecureStore(): Native<SecureStore> {
  const created = createNativeObject<SailTubeSecureStore>('SailTubeSecureStore');
  if (!created.available) return created;
  const native = created.object;
  return {
    available: true,
    object: {
      remove: name => native.remove(name),
    },
  };
}
