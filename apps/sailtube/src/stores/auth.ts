import {create} from 'zustand';
import type {Account, AuthErrorCode, Pairing} from '../native/google-auth';
import type {UnavailableReason} from '../native/nitro';

/** Why the last pairing or connection ended, for one message on the account screen. */
export type AuthNotice = 'denied' | 'expired' | 'cancelled' | 'start-failed' | AuthErrorCode;

/**
 * Account state the UI may show. Nothing here is secret: tokens and the device
 * code stay in the native object. `pairing` exists only while a code is live.
 */
export type AuthView =
  | {readonly status: 'unavailable'; readonly reason: UnavailableReason}
  | {readonly status: 'not-configured'}
  | {readonly status: 'signed-out'; readonly notice?: AuthNotice}
  | {readonly status: 'starting'}
  | {readonly status: 'waiting'; readonly pairing: Pairing}
  | {readonly status: 'connected'; readonly account: Account};

export const useAuthStore = create<{readonly view: AuthView}>()(() => ({
  view: {status: 'signed-out'},
}));
