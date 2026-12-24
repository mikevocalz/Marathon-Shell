import { HybridObject } from 'nitro-core';

/** What the person needs to approve the device on a phone or computer. */
export interface PairingData {
  /** Google's `verification_url`, unchanged. */
  verificationUrl: string;
  /** Google's `user_code`, unchanged and case-sensitive. */
  userCode: string;
  /** Google's polling `interval`, in seconds. Informational: polling is native. */
  intervalSeconds: number;
  /** Milliseconds since the Unix epoch when the code stops working. */
  expiresAtMs: number;
}

/** The connected account, for display. Carries no token, scope grant or device code. */
export interface AccountData {
  /** The stable OpenID `sub`, or '' when no account is connected. */
  subject: string;
  displayName: string;
  email: string;
  /** '' when Google returned no picture. */
  avatarUrl: string;
}

/** One step of the device authorization grant. */
export interface AuthStateData {
  /**
   * `signed-out`, `pending`, `slow-down`, `denied`, `expired`, `cancelled`,
   * `connected` or `failed`.
   */
  status: string;
  /** The interval now in force, in seconds; it grows after `slow-down`. 0 outside a pairing. */
  intervalSeconds: number;
  /**
   * '' unless `status` is `failed`. Then one of `network-unavailable`,
   * `malformed-response`, `scope-mismatch`, `invalid-grant` or
   * `credential-store-failed`.
   */
  errorCode: string;
}

/**
 * Google's OAuth 2.0 device authorization grant for the "TVs and Limited
 * Input devices" client type. The native side owns HTTP, the polling cadence,
 * token refresh and the stored refresh credential. Nothing on this class
 * returns a token, a device code or a raw OAuth response.
 */
export declare class SailTubeGoogleAuth extends HybridObject {
  /** False when the build carries no OAuth client id. {@linkcode startPairing} then rejects with `NOT_CONFIGURED`. */
  readonly isConfigured: boolean;
  /**
   * Requests a device code and starts polling at Google's interval. A second
   * call while one pairing is pending cancels the first. Rejects with
   * `NOT_CONFIGURED`, `NETWORK_UNAVAILABLE` or `MALFORMED_RESPONSE`.
   */
  startPairing(): Promise<PairingData>;
  /** Stops polling and reports `cancelled`. Resolves when no pairing is pending. */
  cancelPairing(): Promise<void>;
  /** Delivers the current state, then changes. Returns an id for {@linkcode removeListener}. */
  addOnStateChangedListener(listener: (state: AuthStateData) => void): number;
  /** Idempotent. */
  removeListener(id: number): void;
  /** Reads the stored credential's account; `subject` is '' when signed out. */
  getAccount(): Promise<AccountData>;
  /**
   * Revokes the credential at Google when the network allows, then deletes the
   * local credential either way.
   */
  disconnect(): Promise<void>;
}
