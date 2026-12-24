# SailTube native and Rust contracts

## Nitro v1 boundary

Use Nitro v1 HybridObjects generated from .nitro.ts specifications. Each primary object has one lifecycle and one responsibility. No Expo Modules, TurboModule fallback, handwritten JSI, or generic NativeBridge command dictionary.

Proposed public objects:

- **SailTubePlayback:** factory for playback sessions; exposes capability discovery and createSession(options).
- **SailTubePlaybackSession:** owns one media session; async prepare/play/pause/seek/setVolume/setRate/selectTrack/dispose and typed state/error listeners.
- **SailTubeInput:** subscription to semantic R1 wheel/action/back events; returns an explicit disposable subscription.
- **SailTubeSecureStore:** narrow credential read/write/delete operations using Marathon's approved secure credential backend; never exposes raw filesystem paths or token values to logs.

Factories return ready handles. Reconfiguration returns a new handle and invalidates the old target. Session disposal is idempotent. All pending async operations are cancelled or rejected with a typed disposed/session-replaced error. Native callbacks are detached before the underlying media/player object is destroyed.

Keep the UI thread free of network, decoder setup and disk I/O. Native media owns its decoder clock and surface lifecycle. JS receives coalesced snapshots, not a callback for every decoded frame.

## Rust workspace

Start with small focused crates only after verifying existing workspace capabilities:

- **sailtube-domain:** typed media identifiers, normalized metadata, playback state and policy-safe error types.
- **sailtube-catalog:** provider-neutral result mapping and pagination contracts.
- **sailtube-cache:** bounded metadata/thumbnail cache index, LRU eviction and cache-budget accounting.
- **sailtube-provider-youtube:** official API integration only, behind explicit auth/quota/policy checks.
- **sailtube-nitro:** narrow CXX/Nitro integration only if the current Nitro toolchain supports the target ABI and QNX build.

Do not add every crate in the first patch. Avoid a speculative downloader or stream extractor. Keep the native media backend behind an adapter that can select the already-supported Marathon/QNX path and reports codec/surface capabilities rather than guessing.

## Error and cancellation contract

Use typed errors for invalid media ID, unavailable content, unsupported codec, auth required, quota exceeded, network unavailable, timeout, cancellation, decoder failure and disposed session. Preserve provider request IDs for diagnostics without logging credentials. Every remote request has a deadline, cancellation path and bounded retry policy. Do not retry auth, policy or unsupported-format failures.

## Secure state

OAuth credentials are stored only through the native secure credential service. Zustand stores only account display state and non-secret capability flags. No token, cookie, authorization header or signed stream URL may be persisted in logs, analytics, crash reports or ordinary key-value storage.

## Required verification

- Type-check Nitro specs and generated bindings against the pinned Nitro v1 toolchain.
- Verify QNX ABI/linkage and the actual device media backend before advertising support.
- Exercise prepare/cancel/dispose races, background/foreground transitions and repeated source changes.
- Verify surface release and audio focus after route changes and process suspension.
- Profile cold start, first decoded frame, wheel-to-seek latency, JS frame time, native memory and cache eviction on the R1.
