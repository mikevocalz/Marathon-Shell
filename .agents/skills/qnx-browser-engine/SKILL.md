---
name: qnx-browser-engine
description: Port, integrate, debug and validate native browser engines on QNX, including Chromium/Berry, WPE WebKit, Qt Quick surfaces, EGL/Screen graphics, process isolation and IPC. Use for Shuri on Rabbit R1 or Marathon Desktop.
---

# QNX browser engine engineering

## Start with repository evidence

1. Read `docs/design/shuri-r1-browser-architecture.md` and the current browser engine sources. The document is not on `main` yet: until PR #53 merges, read it on the `docs/shuri-r1-browser-architecture` branch.
2. Inspect `apps/pacific/webview/README.md` and its CMake/source before proposing a replacement. Pacific currently embeds WPE WebKit in Qt Quick.
3. Inspect the exact target QNX image, ABI, SDK, compiler, GPU and compositor. Never infer these from another BlackBerry or QNX device.
4. Inspect the `berry-v3`, `berry-v3-mp-experiment` and `qnx-bb10-v3` branches of Berry's Chromium port (https://github.com/sw7ft/chromium-for-bb10) by commit SHA. Branch names alone are not a reproducible dependency. The Berry Browser repository (https://github.com/sw7ft/berry-browser) has only `main` and holds the product, not the engine.

## Architecture rules

- Keep browser chrome and page rendering separate.
- Keep a backend-neutral native engine contract; implement WPE and Chromium adapters only where each is supported.
- A tab has exactly one rendering backend.
- The engine owns HTML, JavaScript, TLS, cookies, cache, storage and page networking.
- Rust services own browser metadata and policy helpers, not a second browser network stack.
- Use Qt Quick/native surfaces for rendering. Never embed a WebView to render the browser chrome.
- The React Native QNX/Fabric + NYC Tron browser controls are on the `feat/shuri-r1-search` branch, not on `main`. Carry them over only where their integration is verified.
- Do not add Expo native modules (the Expo Modules API). Use a Nitro V1 HybridObject in C++ only for a necessary JS/native boundary. Expo Router through react-native-qnx's `expo-router-qnx` port is allowed for routing.

## Graphics and process validation

- Verify QNX Screen, EGL, GL extensions, native buffers, surface ownership and compositor compatibility.
- Measure whether the frame path is GPU-shared or copied through CPU memory.
- Keep a correct software fallback only when supported and bounded.
- Test touch, scroll, keyboard, IME, resize, orientation, suspend/resume and display recreation.
- Verify renderer process startup, crash cleanup, handle passing, shared memory and process restart behavior.
- Do not assume Linux Wayland dma-buf or `SCM_RIGHTS` behavior exists unchanged on QNX.

## Security

- Treat page content and renderer IPC as untrusted.
- Preserve certificate validation, origin isolation and renderer sandbox boundaries.
- Validate URL schemes, redirect destinations, popup requests and download paths.
- Permissions are origin-scoped and deny by default until the user decides.
- Private profiles must not persist cookies, history, cache, local storage or session state.

## Performance

- Establish R1 baseline before tuning.
- Separate DNS/TLS/network, script, layout, paint, first-present, input latency and frame pacing.
- Measure cold and warm runs with fixed fixtures and record device/build metadata.
- Evaluate ThinLTO, PGO, allocator and cache changes independently.
- Never trade security or standards compatibility for a benchmark score.

## Definition of done

A build is not a working browser. Require actual-device HTTPS rendering, JavaScript, input/IME, back/forward, tabs, profile isolation, downloads/media capability reporting, renderer recovery and memory/handle soak tests. Report unsupported features as unsupported.
