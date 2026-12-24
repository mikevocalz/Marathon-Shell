# Shuri R1 browser architecture

Status: RFC for implementation PRs. This document records the target architecture; it does not claim that Chromium is already integrated or that R1 hardware validation has passed.

## Current repository facts

- The current `main` branch contains `apps/pacific/webview`, a Qt 6 Quick module that embeds WPE WebKit through the legacy libwpe + WPEBackend-fdo path.
- Pacific documents GPU frame import through EGLImage and a slower wl_shm/software fallback. It requires Qt Quick's OpenGL RHI.
- Pacific already supplies a browser-facing WebView API, profiles, navigation, script execution, permissions, history, media and input integration.
- `crates/marathon-websearch` is a Rust search/content-extraction service. It is not a browser page renderer.
- The previous `feat/shuri-r1-search` branch contains an older Shuri UI based on Qt WebEngine and React Native QNX/Fabric controls. It is 353 commits ahead and 1,907 behind current `main`; it must not be merged wholesale.
- The previous branch's `apps/browser/CMakeLists.txt` makes Qt WebEngine optional through `HAVE_WEBENGINE`. That is not proof that a complete, supported engine is available on the Rabbit R1.

## Existing browser UI baseline

The current `main` branch already contains a substantial Pacific browser UI, not just a WebView demo:

- `apps/pacific/ui/qml/components/Browser.qml` owns normal/private tab models, view registration, tab opening/closing, session restore/save, background lifecycle, content-filter settings and private-profile cleanup.
- `apps/pacific/ui/qml/pages/BrowserPage.qml` implements the browser page, toolbar behavior, gestures, tab switching and back/forward swipe navigation.
- `apps/pacific/webview` exposes the native WPE WebKit view and minibrowser test harness.

The first implementation pass must preserve and regression-test this existing QML/Silica browser. Do not replace it with a new shell or discard its tab/session/private-mode behavior while reconstructing Shuri. React Native QNX / NYC Tron can be a separate browser-chrome frontend where that app target is present; it must consume the same native engine contract rather than fork engine behavior.

## Product goal

Shuri must behave as a complete, responsive browser on Rabbit R1 and Marathon Desktop:

- Render modern websites, not screenshots or extracted article text.
- Execute JavaScript and support modern browser storage and web APIs.
- Navigate HTTPS pages with certificate validation.
- Support tabs, back/forward, reload/stop, find-in-page, bookmarks, history, private sessions, downloads, media, permissions and external links.
- Remain responsive during page load, script execution, memory pressure and renderer crashes.
- Use the existing NYC Tron / React Native QNX controls where that integration is supported; keep browser content in a native rendering surface.
- Avoid an Expo Modules implementation. Native JS integration must use the repository's existing QNX host and the agreed Nitro V1/C++ approach where a Nitro boundary is actually needed.

## Engine strategy: one contract, selectable native backend

Introduce a narrow engine contract between Shuri's UI and the native page renderer. The contract is not a second browser engine and must not reimplement HTML, JavaScript, TLS, cookies or HTTP caching.

Initial adapters:

1. **Pacific WPE adapter** — preserve and reuse the current WPE WebKit / Pacific implementation on platforms where its dependencies and graphics path are supported.
2. **Berry Chromium/QNX adapter** — evaluate and port the Berry V3 Chromium work for the R1 only after validating the exact R1 QNX image, ABI, GPU, graphics driver, compositor and toolchain.
3. **Unsupported adapter** — expose an explicit unavailable state with a useful diagnostic. Never silently render a fake page or downgrade to a network-fetch-and-HTML-text view while claiming browser support.

The selected backend is determined at build/runtime from compiled capabilities, not user-agent sniffing. A device must never load both engines for the same tab.

### Engine contract

Define a small C++ interface owned by the native browser host:

- create/destroy a page or tab
- load/stop/reload URL
- navigate back/forward
- report title, URL, load state, progress and security state
- dispatch touch, pointer, keyboard, IME and accessibility input
- resize and update device scale factor
- provide a composited native surface or frame handle
- request/resolve browser permissions
- expose download, popup, media and renderer-crash events
- create normal and ephemeral/private profiles
- capture diagnostics and lifecycle metrics

The contract must use explicit result/error types and lifecycle states. It must not leak backend-specific classes into QML or JS. Async work must be cancellable and callbacks must not outlive their page/session.

### Rendering path

- Keep page rendering native. Do not put a browser inside a React Native WebView.
- Use GPU-backed frame/surface sharing where the platform supports it.
- On QNX, validate the actual Screen/EGL/GL extensions and buffer-sharing primitives. Do not assume Linux Wayland dma-buf paths are available.
- Keep a software fallback only where it is correct and bounded; expose when it is active and measure its cost.
- Ensure resize, rotation, device scale and display sleep/wake are handled without stale surfaces.
- Keep browser chrome and page rendering separate so a hung renderer cannot freeze address-bar and tab controls.

### Ownership boundaries

- **React Native QNX / NYC Tron:** browser chrome and user interaction only.
- **Qt Quick native host:** window/surface lifecycle, input routing, composition and platform integration.
- **Engine adapter:** page lifecycle and backend-neutral browser operations.
- **WPE or Chromium:** standards implementation, JavaScript, networking, cookies, cache, storage and page rendering.
- **Rust services:** browser-owned metadata, search, history indexing, download bookkeeping and policy helpers. Rust must not duplicate Chromium/WPE networking or page execution.

## Security requirements

- Isolate renderer processes where the backend and QNX process model support it.
- Treat page content, URLs, redirects, downloads, extensions and IPC payloads as untrusted.
- Keep private profiles ephemeral: no persistent cookies, history, cache, local storage or downloads unless the user explicitly exports a file.
- Gate camera, microphone, location, notifications, clipboard and file access through explicit per-origin permission decisions.
- Validate URL schemes and reject unsafe schemes by default. Handle `file:`, `javascript:`, custom schemes and external protocols separately.
- Preserve TLS certificate validation. No insecure certificate bypass in production builds.
- Restrict renderer IPC to versioned, typed messages with bounds checks and origin/session association.
- Never put credentials, cookies or page contents in routine logs.

## Acceptance criteria

A backend is considered supported on R1 only when all of the following pass on the actual device image:

- A real page paints pixels through the native surface path.
- HTTPS certificate validation and redirects work.
- JavaScript, DOM updates, local storage and session cookies work.
- Input, scroll, selection, text entry and IME work.
- Video/audio, downloads, popups and permission prompts behave correctly or report a documented unsupported capability.
- Renderer crash/restart does not crash the shell or lose unrelated tabs.
- Private browsing leaves no persistent profile data after exit.
- Repeated navigation and tab churn do not leak file descriptors, surfaces or memory.
- A cold start and warm navigation benchmark is recorded with device/build metadata.

## Implementation sequence

1. Rebase/reconstruct the useful Shuri controls from the old feature branch onto current `main`; do not merge its stale 353-commit history.
2. Extract the browser-neutral engine contract and keep the existing Pacific WPE adapter working.
3. Build a minimal native R1 proof: create a page, load HTTPS, paint a frame, accept touch input and report load state.
4. Evaluate the Berry V3 Chromium branch against the R1 QNX toolchain and graphics stack.
5. Add the Chromium adapter only after the proof demonstrates a viable native render path.
6. Reconnect NYC Tron controls through the native host, preserving accessibility and responsive layout.
7. Add security, performance and real-device regression gates before declaring Shuri production-ready.

## Explicit non-goals

- Rewriting Chromium or WebKit in Rust.
- Using Rust HTML parsers as a substitute for a browser engine.
- Running two browser engines per tab.
- Claiming full browser support based only on a successful build or a screenshot.
- Copying Berry binaries without rebuilding for the exact target ABI and auditing their source/license requirements.
