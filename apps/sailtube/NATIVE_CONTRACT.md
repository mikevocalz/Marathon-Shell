# SailTube native and Rust contracts

## Nitro v1 boundary

Use Nitro v1 HybridObjects generated from .nitro.ts specifications. Each primary object has one lifecycle and one responsibility. No Expo Modules, TurboModule fallback, handwritten JSI, or generic NativeBridge command dictionary.

The specs are in `native/specs/`. `tools/nitro-codegen.mjs` generates one `*.binding.cpp` per spec into `native/generated/` with the pinned `react-native-qnx` generator, and `check.cjs` fails when a committed binding is out of date. The bindings register each class in namespace `rnqnx::nitro` and `static_assert` every member signature against a `SailTube*.hpp` header. Those headers and their implementations are not written, so nothing here has been compiled.

The pinned generator has no unions, no optional fields and no HybridObject return types. Because of that, states and error codes cross as strings that `src/native/` validates, listeners return a numeric id for `removeListener(id)` (as the pinned `QnxWindows` class does), and there is no session factory.

Public objects:

- **SailTubePlaybackSession:** owns one media session and its surface. Constructing it opens the session. `load(mediaId)`, `play()`, `pause()`, `seekTo(positionMs)`, `getSnapshot()`, a coalesced snapshot listener, `capabilities` and `dispose()`. Volume, rate and track selection are not in the spec yet.
- **SailTubeInput:** one listener for semantic R1 events: `wheel` with signed detents, `action`, `action-long`, `back`.
- **SailTubeSecureStore:** `remove(name)` only. JS cannot read or write a credential; the auth object does that natively.
- **SailTubeGoogleAuth:** owns Google device authorization, polling, token refresh, account identity and disconnect. Its JS-facing API returns pairing metadata and non-secret account presentation only; tokens remain inside the native/API adapter boundary. See [AUTH_SPEC.md](./AUTH_SPEC.md) for protocol, scopes, lifecycle and acceptance tests.

Session disposal is idempotent. All pending async operations are cancelled or rejected with a typed disposed/session-replaced error. Native callbacks are detached before the underlying media/player object is destroyed.

Keep the UI thread free of network, decoder setup and disk I/O. Native media owns its decoder clock and surface lifecycle. JS receives coalesced snapshots, not a callback for every decoded frame.

## Google authorization ownership

- Use Google's registered TVs and Limited Input Devices OAuth client and device authorization grant.
- Native auth owns device-code polling cadence, cancellation, token refresh and secure credential persistence.
- Never expose refresh/access/ID tokens, device codes or authorization headers to Zustand, route params, logs, analytics or crash reports.
- The UI receives only the verification URL, user code, expiry/status and non-secret account profile.
- Keep public YouTube API access available when signed out. Request only the minimum supported scopes; device flow does not support YouTube's `youtube.force-ssl` scope.
- Do not embed a confidential client secret in the application binary. If required by the selected client configuration, use an approved backend broker.

## Rust workspace

Start with small focused crates only after verifying existing workspace capabilities:

- **sailtube-domain:** typed media identifiers, normalized metadata, playback state and policy-safe error types.
- **sailtube-catalog:** provider-neutral result mapping and pagination contracts.
- **sailtube-cache:** bounded metadata/thumbnail cache index, LRU eviction and cache-budget accounting.
- **sailtube-provider-youtube:** official API integration only, behind explicit auth/quota/policy checks.
- **sailtube-auth-google:** typed device authorization state machine and response parsing only if the existing Rust/QNX ABI supports it; keep secret storage and token refresh inside the approved native secure boundary.
- **sailtube-nitro:** narrow CXX/Nitro integration only if the current Nitro toolchain supports the target ABI and QNX build.

Do not add every crate in the first patch. Avoid a speculative downloader or stream extractor. Keep the native media backend behind an adapter that can select the already-supported Marathon/QNX path and reports codec/surface capabilities rather than guessing.

## Error and cancellation contract

Use typed errors for invalid media ID, unavailable content, unsupported codec, auth required, quota exceeded, network unavailable, timeout, cancellation, decoder failure and disposed session. Preserve provider request IDs for diagnostics without logging credentials. Every remote request has a deadline, cancellation path and bounded retry policy. Do not retry auth, policy or unsupported-format failures.

Google auth additionally distinguishes authorization_pending, slow_down, access_denied, expired_token, invalid_grant, scope_mismatch, TLS/network failure and malformed response. Cancellation and disconnect are idempotent; disconnect deletes local credentials even if remote revocation fails.

## Secure state

OAuth credentials are stored only through the native secure credential service. Zustand stores only account display state and non-secret capability flags. No token, cookie, authorization header, device code or signed stream URL may be persisted in logs, analytics, crash reports or ordinary key-value storage.

## Required verification

- Done in CI: type-check the Nitro specs against the pinned `nitro-core` and check the generated bindings are current. Not done: compile the bindings.
- Verify QNX ABI/linkage and the actual device media backend before advertising support.
- Verify Google OAuth client type, exact supported scopes, QNX TLS/network behavior and refresh/revocation handling.
- Exercise auth polling cancellation, expiry, slow_down, denied, offline, refresh and disconnect paths.
- Exercise prepare/cancel/dispose races, background/foreground transitions and repeated source changes.
- Verify surface release and audio focus after route changes and process suspension.
- Profile cold start, first decoded frame, wheel-to-seek latency, JS frame time, native memory and cache eviction on the R1.
