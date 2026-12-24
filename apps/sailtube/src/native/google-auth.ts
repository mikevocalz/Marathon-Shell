import type {SailTubeGoogleAuth} from '../../native/specs/SailTubeGoogleAuth.nitro';
import {createNativeObject, oneOf, subscription} from './nitro';
import type {ListenerSubscription, Native} from './nitro';

const STATUSES = [
  'signed-out',
  'pending',
  'slow-down',
  'denied',
  'expired',
  'cancelled',
  'connected',
  'failed',
] as const;
export const AUTH_ERRORS = [
  'network-unavailable',
  'malformed-response',
  'scope-mismatch',
  'invalid-grant',
  'credential-store-failed',
] as const;

export type AuthErrorCode = (typeof AUTH_ERRORS)[number];

/** One step of the device authorization grant. */
export type AuthState =
  | {readonly status: Exclude<(typeof STATUSES)[number], 'failed'>}
  | {readonly status: 'failed'; readonly errorCode: AuthErrorCode};

/** What the pairing screen shows. None of it is secret. */
export interface Pairing {
  readonly verificationUrl: string;
  readonly userCode: string;
  readonly expiresAtMs: number;
}

/** The connected account, for display. */
export interface Account {
  readonly subject: string;
  readonly displayName: string;
  readonly email: string;
  readonly avatarUrl?: string;
}

/** The typed face of {@linkcode SailTubeGoogleAuth}. No member returns a token or a device code. */
export interface GoogleAuth {
  /** False when the build carries no OAuth client id. */
  readonly isConfigured: boolean;
  /** Rejects with `CODE: reason`, where the code is `NOT_CONFIGURED` or an upper-case {@linkcode AuthErrorCode}. */
  startPairing(): Promise<Pairing>;
  cancelPairing(): Promise<void>;
  /** Delivers the current state, then changes. */
  addOnStateChangedListener(listener: (state: AuthState) => void): ListenerSubscription;
  /** Resolves `undefined` when no account is connected. */
  getAccount(): Promise<Account | undefined>;
  disconnect(): Promise<void>;
}

/** Opens the Google account object, or reports why this host has none. */
export function openGoogleAuth(): Native<GoogleAuth> {
  const created = createNativeObject<SailTubeGoogleAuth>('SailTubeGoogleAuth');
  if (!created.available) return created;
  const native = created.object;
  return {
    available: true,
    object: {
      isConfigured: native.isConfigured,
      async startPairing() {
        const {verificationUrl, userCode, expiresAtMs} = await native.startPairing();
        return {verificationUrl, userCode, expiresAtMs};
      },
      cancelPairing: () => native.cancelPairing(),
      addOnStateChangedListener: listener =>
        subscription(
          id => native.removeListener(id),
          native.addOnStateChangedListener(data => {
            const status = oneOf(STATUSES, data.status, 'auth status');
            listener(
              status === 'failed'
                ? {status, errorCode: oneOf(AUTH_ERRORS, data.errorCode, 'auth error')}
                : {status}
            );
          })
        ),
      async getAccount() {
        const {subject, displayName, email, avatarUrl} = await native.getAccount();
        if (subject === '') return undefined;
        return avatarUrl === ''
          ? {subject, displayName, email}
          : {subject, displayName, email, avatarUrl};
      },
      disconnect: () => native.disconnect(),
    },
  };
}
