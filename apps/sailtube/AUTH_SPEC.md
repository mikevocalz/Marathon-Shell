# SailTube Google / YouTube account authorization

## Status

Built: the `SailTubeGoogleAuth` and `SailTubeSecureStore` Nitro specs, their generated bindings, the JS controller (`src/auth/controller.ts`), the store and the two routes. They are tested in Node against a test double of the native object. Not built: the native object itself. No OAuth client is registered, no request has been made to Google, and nothing below under "Protocol and lifecycle" has run. On a host without the native object the account screen says account connection isn't available.

## Goal

Provide a first-class Google account connection flow on Rabbit R1 without asking the user to type a password on the device. Use Google's OAuth 2.0 device authorization grant for the registered **TVs and Limited Input Devices** client type.

This is account authorization for YouTube Data API features. It is not a YouTube playback implementation and does not grant permission to extract media stream URLs.

## User experience

1. Settings → Account shows **Connect YouTube** and the current account state.
2. Selecting Connect starts a device authorization request. Show a focused R1 pairing screen with Google's returned verification URL and exact, case-sensitive user code.
3. Offer a QR code for the returned verification URL when the R1 display/runtime can render one reliably. The URL and code remain usable without QR.
4. The user opens that URL on a phone or computer, enters the code, signs in to Google if needed, and approves the requested access.
5. SailTube polls at Google's returned interval. Show clear states: waiting for approval, approved/connected, denied, expired, network error, and cancelled. Never poll faster than instructed; honor `slow_down`.
6. On success, persist the refresh credential in the native secure credential store, fetch the minimal account profile, and show the account identity. Do not show or log tokens.
7. Disconnect revokes the stored credential when possible, then deletes local secure credentials and clears account presentation state.

The pairing screen must support the R1 480 × 640 portrait viewport, wheel/focus navigation, action button and hardware Back. Back cancels the in-flight authorization and polling request. The user code must be copyable/shareable through a supported native action when available.

## OAuth configuration and scopes

- Register a dedicated Google OAuth client using application type **TVs and Limited Input devices**. Do not reuse a web client ID.
- Discover the device authorization endpoint from Google's OAuth discovery metadata when practical; the current documented endpoint is `https://oauth2.googleapis.com/device/code`. The token endpoint is `https://oauth2.googleapis.com/token`.
- Initial least-privilege scopes:
  - `openid`
  - `profile`
  - `email`
  - `https://www.googleapis.com/auth/youtube.readonly`
- Request no write scopes in the initial release.
- Device authorization supports YouTube `youtube` and `youtube.readonly`, but **does not support** `youtube.force-ssl`. Do not promise comment, rating, caption-editing or other capabilities that require unsupported scopes. Revisit those capabilities only with a separately reviewed, supported authorization design.
- Public YouTube search/metadata may use an API key and should remain available when signed out. Private/account-specific API calls require OAuth.
- OAuth credentials must be provisioned through environment/build configuration. Never commit client secrets. Do not embed a confidential client secret in the app binary; if the selected Google client configuration requires one, use an approved backend token broker rather than shipping it.

## Protocol and lifecycle

- Start: POST form-encoded `client_id` and requested `scope` to the device authorization endpoint. Parse `device_code`, `user_code`, `verification_url`, `expires_in`, and `interval`.
- Poll: POST form-encoded `client_id`, `device_code`, and `grant_type=urn:ietf:params:oauth:grant-type:device_code` to the token endpoint. Google's [device flow reference](https://developers.google.com/identity/protocols/oauth2/limited-input-device) lists `client_secret` among this request's parameters, so plan for the token broker described above and never ship the secret.
- Honor the server-provided interval and expiry. Handle `authorization_pending`, `slow_down`, `access_denied`, `expired_token`, transient network failures, cancellation and malformed responses as distinct typed outcomes.
- On approval, validate granted scopes and the ID token (issuer, audience, signature, expiry and subject) before trusting identity claims. Use the stable OIDC `sub` as account identity; email is display information, not the primary key.
- Store refresh token and any required credential metadata only in native secure storage. Keep access tokens in memory where possible; refresh them natively before expiry. Never persist device codes or user codes.
- Reuse a valid stored refresh token; do not start a new consent flow on every launch. Handle revoked/expired refresh tokens by returning to signed-out state and asking the user to reconnect.
- Disconnect should call Google's revocation endpoint when possible, then delete local credentials even if the network is unavailable.

## Native / Rust architecture

The contract is `native/specs/SailTubeGoogleAuth.nitro.ts`, a Nitro v1 HybridObject (no Expo Modules, handwritten JSI or TurboModule fallback):

- `isConfigured` → false when the build carries no OAuth client ID.
- `startPairing()` → verification URL, user code, interval and expiry. Starts native polling. One pairing at a time, so there is no session id.
- `cancelPairing()` → idempotent cancellation.
- `addOnStateChangedListener(listener)` / `removeListener(id)` → `signed-out`, `pending`, `slow-down`, `denied`, `expired`, `cancelled`, `connected` or `failed` with an error code.
- `getAccount()` → stable subject, display name, email and avatar URL. No token fields.
- `disconnect()` → revoke best-effort and delete local secrets.

Access tokens for API calls stay inside native code and are not on this JS-facing class.

The auth object owns HTTP requests, polling cadence, refresh, credential persistence, cancellation and redacted diagnostics. Prefer the existing Marathon secure credential backend through `SailTubeSecureStore`; verify its real QNX implementation before wiring it. Rust may own typed protocol parsing/state transitions if the repository's Rust/QNX ABI supports it, but do not add a new generic networking or credential framework just for this feature.

## Zustand presentation state

`src/stores/auth.ts` stores one of:
- `unavailable` with the reason the native object is missing
- `not-configured`
- `signed-out`, with an optional notice (`denied`, `expired`, `cancelled`, `start-failed` or an error code)
- `starting`
- `waiting` with `verificationUrl`, `userCode` and `expiresAtMs`
- `connected` with `account: { subject, displayName, email, avatarUrl? }`

Never put access tokens, refresh tokens, ID tokens, device codes, authorization headers, cookies or raw OAuth responses in Zustand, route params, analytics, crash reports, logs or ordinary key-value storage. Clear transient pairing data on completion, cancellation and expiry.

## Route integration

Expo Router remains the only router:
- `app/settings/account.tsx` — account status and connect/disconnect actions.
- `app/auth/youtube.tsx` — device pairing and waiting state.
- Keep the auth session alive in a root-level controller so route transitions do not restart polling. Route params contain no secrets.
- Hardware Back cancels the authorization flow before delegating to Expo Router.

Use NYC Tron UI components. Do not add a parallel navigation stack.

## Acceptance tests

- Signed-out public browsing works without OAuth.
- Device code and verification URL are displayed exactly as returned by Google.
- Polling follows server interval; `slow_down` increases the interval; expiry stops polling.
- Pending, denied, expired, offline, malformed-response and cancellation paths are deterministic and accessible.
- A successful grant persists refresh credentials securely and restores account presentation after app restart.
- Access-token refresh works without exposing token values to JS/Zustand/logs.
- Disconnect revokes best-effort and always clears local credentials.
- Revoked refresh token returns to signed-out state with a reconnect action.
- Scope mismatch never enables unsupported account features.
- No client secret, token or device code appears in repository history, logs, analytics or crash reports.
- Verify Google OAuth client configuration, QNX networking/TLS, Nitro code generation and physical R1 behavior before declaring this feature shipped.

## Official references

- [Google OAuth for TVs and Limited-Input Devices](https://developers.google.com/identity/protocols/oauth2/limited-input-device)
- [Google Sign-In on TVs and Limited Input Devices](https://developers.google.com/identity/gsi/web/guides/devices)
- [YouTube Data API authorization and scope support](https://developers.google.com/youtube/data/guides/authentication)
- [OAuth 2.0 Device Authorization Grant (RFC 8628)](https://www.rfc-editor.org/rfc/rfc8628)
