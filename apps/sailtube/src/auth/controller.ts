// Owns the native Google account object for the life of the app, so leaving
// the pairing route does not restart polling. It publishes only what
// stores/auth.ts allows.
import {openGoogleAuth} from '../native/google-auth';
import {AUTH_ERRORS} from '../native/google-auth';
import type {AuthState, GoogleAuth} from '../native/google-auth';
import {GOOGLE_CREDENTIAL, openSecureStore} from '../native/secure-store';
import {useAuthStore} from '../stores/auth';
import type {AuthNotice, AuthView} from '../stores/auth';

let auth: GoogleAuth | undefined;

const publish = (view: AuthView) => useAuthStore.setState({view});

/** The notice for a rejected `startPairing`, from the `CODE` at the front of its message. */
function startFailure(error: unknown): AuthNotice {
  const message = error instanceof Error ? error.message : String(error);
  const code = (message.split(':', 1)[0] ?? '').toLowerCase().replaceAll('_', '-');
  return AUTH_ERRORS.find(known => known === code) ?? 'start-failed';
}

async function showAccount(native: GoogleAuth, notice?: AuthNotice): Promise<void> {
  const account = await native.getAccount();
  if (account) publish({status: 'connected', account});
  else publish(notice === undefined ? {status: 'signed-out'} : {status: 'signed-out', notice});
}

function onState(native: GoogleAuth, state: AuthState): void {
  switch (state.status) {
    case 'pending':
    case 'slow-down':
      // The pairing on screen is still live; native polling changed pace.
      return;
    case 'connected':
    case 'signed-out':
      void showAccount(native);
      return;
    case 'failed':
      publish({status: 'signed-out', notice: state.errorCode});
      return;
    default:
      publish({status: 'signed-out', notice: state.status});
  }
}

/** Opens the native account object once and shows the stored account, if there is one. */
export function startAuth(): void {
  if (auth) return;
  const opened = openGoogleAuth();
  if (!opened.available) {
    publish({status: 'unavailable', reason: opened.reason});
    return;
  }
  const native = opened.object;
  auth = native;
  if (!native.isConfigured) {
    publish({status: 'not-configured'});
    return;
  }
  native.addOnStateChangedListener(state => onState(native, state));
}

/** Asks Google for a device code. The pairing screen reads the result from the store. */
export async function connect(): Promise<void> {
  if (!auth || useAuthStore.getState().view.status !== 'signed-out') return;
  publish({status: 'starting'});
  try {
    publish({status: 'waiting', pairing: await auth.startPairing()});
  } catch (error) {
    publish({status: 'signed-out', notice: startFailure(error)});
  }
}

/** Stops a pairing in progress. Native reports `cancelled`, which clears the code from the store. */
export async function cancelPairing(): Promise<void> {
  const status = useAuthStore.getState().view.status;
  if (!auth || (status !== 'starting' && status !== 'waiting')) return;
  await auth.cancelPairing();
}

/**
 * Disconnects the account. If the native disconnect fails, the stored
 * credential is deleted directly, so the device never keeps a credential the
 * person asked to remove.
 */
export async function disconnect(): Promise<void> {
  if (!auth) return;
  try {
    await auth.disconnect();
  } catch {
    const store = openSecureStore();
    if (store.available) await store.object.remove(GOOGLE_CREDENTIAL);
  }
  publish({status: 'signed-out'});
}
