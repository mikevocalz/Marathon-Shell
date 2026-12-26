# SailTube native and Rust contracts

## Nitro v1 boundary

Use Nitro v1 HybridObjects generated from .nitro.ts specifications. Each primary object has one lifecycle and one responsibility. No Expo Modules, TurboModule fallback, handwritten JSI, or generic NativeBridge command dictionary.

The specs are in `native/specs/`. `tools/nitro-codegen.mjs` generates one `*.binding.cpp` per spec into `native/generated/` with the pinned `react-native-qnx` generator, and `check.cjs` fails when a committed binding is out of date. The bindings register each class in namespace `rnqnx::nitro` and `static_assert` every member signature against a `SailTube*.hpp` header. The headers and implementations of three of the five classes are in `native/cpp/`. `SailTubeSecureStore` and `SailTubeGoogleAuth` have none, so the app finds those classes missing and says so.

The pinned generator has no unions, no optional fields and no HybridObject return types. Because of that, states and error codes cross as strings that `src/native/` validates, listeners return a numeric id for `removeListener(id)` (as the pinned `QnxWindows` class does), and there is no session factory.

Public objects:

- **SailTubePlaybackSession:** owns one media session and its surface. Constructing it opens the session. `load(mediaId, url, maxHeight, startMs)`, `play()`, `pause()`, `seekTo(positionMs)`, `setRate(rate)`, `setSurface(x, y, width, height, rotation)`, `setCaption(text)`, `getSnapshot()`, a coalesced snapshot listener, `capabilities` and `dispose()`.
- **SailTubeHttp:** HTTPS GET with a deadline, a 4 MiB limit and cancellation. The pinned React Native QNX host has no Networking module, so there is no `fetch`.
- **SailTubeInput:** one listener for semantic R1 events: `wheel` with signed detents, `action`, `action-long`, `back`.
- **SailTubeSecureStore:** `remove(name)` only. JS cannot read or write a credential; the auth object does that natively.
- **SailTubeGoogleAuth:** owns Google device authorization, polling, token refresh, account identity and disconnect. Its JS-facing API returns pairing metadata and non-secret account presentation only; tokens remain inside the native/API adapter boundary. See [AUTH_SPEC.md](./AUTH_SPEC.md) for protocol, scopes, lifecycle and acceptance tests.

## How the player works

- **Decoding.** `PlaybackEngine` wraps one `QMediaPlayer`. JavaScript receives the position four times a second while playing, and other changes at most once per event loop turn.
- **Picture.** `VideoItem` paints frames with `QPainter`. The R1 shell uses the Qt Quick software backend, where QML's `VideoOutput` has no GPU texture to draw. This is also why the framework's `QtVideo` component is not used, along with its player being destroyed with its view. The item sits behind the React views, and the player route leaves its own background out over it, so sheets and controls can cover the picture.
- **Stream choice.** The catalog picks the tallest file within the limit that carries both picture and sound, 360 lines by default for a 480-pixel-wide screen. Some servers store the sound apart. For those it passes the HLS master playlist and the engine selects the picture track. Qt still downloads the other tracks of such a playlist, so those videos use more data.
- **Sound.** On the R1, `PcmRoute` hands 48 kHz mono samples to Marathon's audio worker through shared memory (`audio/pcm-channel.h`). Qt has no audio device there. An alarm takes the speaker, and pausing never silences it. Elsewhere the engine uses the system's audio output.
- **Visibility.** Going Home, locking or an alarm pauses the video. Coming back does not resume it. There is no background audio.

Session disposal is idempotent. All pending async operations are cancelled or rejected with a typed disposed/session-replaced error. Native callbacks are detached before the underlying media/player object is destroyed.

Keep the UI thread free of network, decoder setup and disk I/O. Native media owns its decoder clock and surface lifecycle. JS receives coalesced snapshots, not a callback for every decoded frame.

## Google authorization ownership

- Use Google's registered TVs and Limited Input Devices OAuth client and device authorization grant.
- Native auth owns device-code polling cadence, cancellation, token refresh and secure credential persistence.
- Never expose refresh/access/ID tokens, device codes or authorization headers to Zustand, route params, logs, analytics or crash reports.
- The UI receives only the verification URL, user code, expiry/status and non-secret account profile.
- Keep public YouTube API access available when signed out. Request only the minimum supported scopes; device flow does not support YouTube's `youtube.force-ssl` scope.
- Do not embed a confidential client secret in the application binary. If required by the selected client configuration, use an approved backend broker.

## Rust

There is no Rust in SailTube yet. The catalog is a page of JSON at a time, which TypeScript checks and maps. A bounded cache with eviction, or a stored queue, would justify a crate. Do not add a downloader or a stream extractor.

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
