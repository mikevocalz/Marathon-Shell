# Shuri R1 browser architecture

Status: RFC. This is the target architecture. Chromium is not integrated, no engine has run on a Rabbit R1, and `main` has no R1 QNX image to run one on (`devices/rabbit/r1/BRINGUP.md`).

## Current repository facts

- `main` contains `apps/pacific/webview`, a Qt 6 Quick module that embeds WPE WebKit 2.54 through the legacy libwpe + WPEBackend-fdo API. The engine is the `wpewebkit` aport (`packaging/packages/wpewebkit`), built for Marathon's Linux images. There is no QNX build of it.
- Pacific's frames reach Qt's scene graph as EGLImages bound to GL textures, with a wl_shm path when the web process paints on the CPU (`apps/pacific/README.md`, `apps/pacific/webview/README.md`). Qt Quick has to run on the OpenGL RHI.
- The web view's QML API (`WebView`, `WebProfile` and the request types in `apps/pacific/webview/README.md`) already covers navigation, profiles, script execution, permissions, downloads, media and input.
- Pacific's Rust is `apps/pacific/core` (`pacific-core`: profile database, sessions, downloads, site settings, HTTPS-first, tab discard policy) and `apps/pacific/app` (the QML plugin `Shipwright.Pacific`, through CXX-Qt).
- `crates/marathon-websearch` is Pilot's web search service. It does not render pages for the browser.
- The previous `feat/shuri-r1-search` branch contains an older Shuri UI based on Qt WebEngine and React Native QNX/Fabric controls. It was 353 commits ahead of `main` and 1,933 behind on 2026-12-24; it must not be merged wholesale.
- The previous branch's `apps/browser/CMakeLists.txt` makes Qt WebEngine optional through `HAVE_WEBENGINE`. An optional link is no evidence that Qt WebEngine exists for the Rabbit R1.

## Existing browser UI baseline

`main` has a complete Pacific browser UI:

- `apps/pacific/ui/qml/components/Browser.qml` owns normal/private tab models, view registration, tab opening/closing, session restore/save, background lifecycle, content-filter settings and private-profile cleanup.
- `apps/pacific/ui/qml/pages/BrowserPage.qml` implements the browser page, toolbar behavior, gestures, tab switching and back/forward swipe navigation.
- `apps/pacific/webview` has the WPE WebKit view and `pacific-minibrowser` (`examples/minibrowser`).
- Its tests are `apps/pacific/ui/tests` (QML over `mockview`, a stand-in for the web view) and `apps/pacific/tests`, both run by CI.

The first implementation pass keeps this QML/Silica browser and its tests passing. Do not replace it with a new shell or drop its tab, session or private-mode behaviour while reconstructing Shuri. `main` has no React Native code. If React Native QNX / NYC Tron chrome is brought over from the old branch, it is a second front end over the same engine contract, and does not fork engine behaviour.

## Product goal

Shuri is a complete browser on the Rabbit R1 and on Marathon OS:

- Render modern websites, not screenshots or extracted article text.
- Execute JavaScript and support modern browser storage and web APIs.
- Navigate HTTPS pages with certificate validation.
- Support tabs, back/forward, reload/stop, find-in-page, bookmarks, history, private sessions, downloads, media, permissions and external links.
- Remain responsive during page load, script execution, memory pressure and renderer crashes.
- Keep page content in a native rendering surface, whichever front end draws the chrome.
- No Expo native modules. Where a JS/native boundary is needed, it is a Nitro V1 HybridObject in C++ (`AGENTS.md`).

## Engine strategy: one contract, selectable native backend

Put a narrow engine contract between Shuri's UI and the page renderer. The contract carries commands and events. It does not implement HTML, JavaScript, TLS, cookies or HTTP caching; the engine does.

Initial adapters:

1. **Pacific WPE adapter.** The current implementation, where WPE WebKit and its graphics path exist. Today that is Marathon's Linux images.
2. **Chromium/QNX adapter.** A port of Berry's Chromium work (https://github.com/sw7ft/chromium-for-bb10) for the R1, after the R1's QNX image, ABI, GPU driver, compositor and toolchain have been checked. Upstream is a QNX port of Chromium's `content_shell` for BlackBerry 10 (QNX 8.0.0, ARMv7-A, 32-bit), developed on a BlackBerry Passport; it runs single-process by default, with multi-process mode as an opt-in setting (upstream `README.md`). `docs/design/shuri-r1-berry-chromium-qnx-port.md` covers the port and `docs/design/shuri-r1-chromium-compatibility-matrix.md` the R1 gate (both PR #54).
3. **No engine.** A build without either reports that the browser is unavailable and why. It never draws fetched HTML, extracted text or a remotely rendered page in place of an engine.

On the R1 neither engine runs today, so the R1 is in the third case until one is ported.

The backend is chosen from what the build contains. A tab has one engine for its whole life.

### Engine contract

A small C++ interface owned by the native browser host. `PacificWebView` already has each of these for WPE; the contract is the part of its API that a second engine can also implement.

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

The contract uses explicit result and error types and lifecycle states. No backend class reaches QML or JS. Async work can be cancelled, and no callback outlives its page or session.

### Rendering path

- Keep page rendering native. Do not put a browser inside a React Native WebView.
- Use GPU-backed frame/surface sharing where the platform supports it.
- On QNX the page's frames would come through Screen, not Wayland: Pacific's EGLImage import depends on WPEBackend-fdo, which hands frames from the web process to the view over a private Wayland connection (`apps/pacific/webview/README.md`). Which Screen buffer-sharing path Qt Quick on the R1 can import is unverified.
- Keep a software fallback only where it is correct and bounded; expose when it is active and measure its cost.
- Ensure resize, rotation, device scale and display sleep/wake are handled without stale surfaces.
- Keep browser chrome and page rendering separate so a hung renderer cannot freeze address-bar and tab controls.

### Ownership boundaries

- **Browser chrome** (Pacific's QML today; React Native QNX / NYC Tron if brought over): controls and user interaction only.
- **Qt Quick native host:** window/surface lifecycle, input routing, composition and platform integration.
- **Engine adapter:** page lifecycle and backend-neutral browser operations.
- **WPE or Chromium:** standards implementation, JavaScript, networking, cookies, cache, storage and page rendering.
- **Rust services** (`pacific-core`): history, bookmarks, sessions, download records, site settings and policy. Rust does not duplicate the engine's networking or page execution.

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

A backend is supported on the R1 when all of these pass on a named R1 image, with the evidence recorded:

- A real page paints pixels through the native surface path.
- HTTPS certificate validation and redirects work.
- JavaScript, DOM updates, local storage and session cookies work.
- Input, scroll, selection, text entry and IME work.
- Video/audio, downloads, popups and permission prompts behave correctly or report a documented unsupported capability.
- Renderer crash/restart does not crash the shell or lose unrelated tabs.
- Private browsing leaves no persistent profile data after exit.
- Repeated navigation and tab churn do not leak file descriptors, surfaces or memory.
- Cold-start and warm-navigation timings are recorded separately, with device and build metadata (`docs/design/shuri-browser-performance-validation.md`, PR #56).

## Implementation sequence

1. Reconstruct the useful Shuri controls from `feat/shuri-r1-search` on current `main`, change by change.
2. Extract the browser-neutral engine contract and keep the existing Pacific WPE adapter working.
3. Build a minimal native R1 proof: create a page, load HTTPS, paint a frame, accept touch input and report load state.
4. Evaluate Berry's Chromium port, pinned by commit, against the R1's QNX toolchain and graphics stack.
5. Add the Chromium adapter only after the proof demonstrates a viable native render path.
6. If NYC Tron controls are brought over, connect them through the native host, keeping accessibility and responsive layout.
7. Add security, performance and real-device regression gates before declaring Shuri production-ready.

## Explicit non-goals

- Rewriting Chromium or WebKit in Rust.
- Using Rust HTML parsers, text extraction or a remote renderer as a substitute for a browser engine.
- Running two browser engines per tab.
- Claiming full browser support based only on a successful build or a screenshot.
- Copying Berry binaries without rebuilding for the exact target ABI and auditing their source/license requirements.
