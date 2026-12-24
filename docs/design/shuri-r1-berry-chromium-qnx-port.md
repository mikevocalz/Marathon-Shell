# Shuri R1: Berry Chromium / QNX port plan

Status: engineering investigation and implementation checklist. No Berry binary is assumed to be compatible with the Rabbit R1.

## Upstream references inspected

- Berry Browser: https://github.com/sw7ft/berry-browser
- Chromium/QNX port: https://github.com/sw7ft/chromium-for-bb10
- V3 engine line: `berry-v3`
- Related branch names: `berry-v3-mp-experiment`, `qnx-bb10-v3`, and older `qnx-bb10`

The V3 branch family is the useful source of engineering work. The separate Berry Browser repository is the product/release surface; the Chromium repository is the engine implementation. Branch names and release labels must be checked against commit SHAs before syncing.

## What we should learn from Berry

Investigate and adapt the upstream work where it is compatible with the target:

- QNX-specific Chromium build and platform integration.
- QNX Screen / EGL graphics and compositor integration.
- Browser-process, renderer-process and IPC behavior under QNX.
- Chromium/Blink/V8/Skia integration and platform build flags.
- Link-time optimization and profile-guided optimization.
- Memory-pressure and allocator behavior on QNX.
- Renderer lifecycle, process recovery and descriptor cleanup.
- Multi-process experiments and any required QNX-specific IPC fixes.

Do not copy reported benchmark percentages into Shuri release claims. Reproduce the benchmark on the R1 with identical device state, test pages, network and build flags.

## Mandatory compatibility audit

Before importing or rebasing any upstream code, record:

1. Exact Rabbit R1 hardware revision and QNX SDP / runtime version.
2. Target CPU architecture, ABI, endianness and supported instruction sets.
3. QNX compiler, linker, sysroot, libc and C++ standard library versions.
4. Available QNX Screen, EGL, OpenGL ES and GPU driver versions/extensions.
5. Surface and buffer-sharing primitives supported by the installed compositor.
6. Available process, thread, shared-memory, file-descriptor and IPC APIs.
7. Required Chromium dependencies and which are already ported.
8. WebKit/Pacific coexistence requirements and any shared system libraries.
9. Upstream license, third-party notices, patches and redistribution constraints.
10. A reproducible minimal build and runtime test on the actual device.

Create a compatibility matrix with columns: upstream feature, source path/commit, R1 support evidence, required patch, test, owner and status. Unknown means blocked, not supported.

## Porting rules

- Pin the upstream Chromium commit and Berry patch set; never build from a floating branch.
- Keep Berry-specific QNX patches in a clearly named patch series or maintained fork branch.
- Do not transplant BB10 binaries or assume BB10 ABI compatibility with the Rabbit R1.
- Preserve upstream notices and third-party licenses. Generate an SBOM for the final engine.
- Keep build flags target-specific. Enable ThinLTO/PGO only after measuring code-size, memory and runtime trade-offs.
- Keep debug symbols and symbolized crash reporting available in CI artifacts, even if release packages are stripped.
- Make the Chromium build reproducible from documented source revisions and toolchain images.
- Never disable TLS verification, site isolation, sandboxing or origin checks to make a port appear functional.
- Do not add a Linux-only dependency to the QNX path without an explicit QNX implementation or a clear compile-time exclusion.

## Minimal vertical slice

The first port milestone is deliberately small:

1. Launch the Chromium browser process on R1.
2. Create one renderer process with the intended security boundary.
3. Load one local test page and one HTTPS test page.
4. Receive a composited frame through the native QNX graphics path.
5. Display it in the Qt Quick host without CPU readback in the normal GPU path.
6. Route touch, scroll, keyboard and IME input to the page.
7. Report URL, title, loading progress, navigation state and renderer termination.
8. Close the tab and prove all child processes, handles and surfaces are released.

Only after this slice works should we add multiple tabs, downloads, media, WebGL and background pages.

## QNX IPC and process model

- Audit the Berry V3 multi-process experiment rather than assuming it is production-ready.
- Verify handle passing, shared-memory ownership, process death and cleanup with QNX-native APIs.
- If the upstream port uses Unix-domain socket ancillary data or `SCM_RIGHTS`, validate the exact QNX implementation and semantics; do not assume Linux behavior.
- Bound IPC message sizes and queues; reject malformed and stale messages.
- Associate every renderer message with a browser context, tab and origin.
- Define process restart limits and a safe crash loop policy.
- Keep browser chrome responsive if a renderer is blocked or killed.

## Build and CI

Add an opt-in QNX Chromium build job that requires an explicitly configured QNX SDK and licensed toolchain. The public CI job must not download proprietary SDKs or expose credentials.

Required CI stages:

- source/patch integrity and license scan
- host-side Chromium unit tests that can run without QNX
- cross-compile smoke test when the SDK is configured
- package/link dependency audit
- QNX device smoke test on an authorized runner or attached test device
- SBOM and third-party notices
- build metadata: Chromium SHA, Berry patch SHA, toolchain version, GN args and target ABI

A green host build is not evidence that the R1 renderer works.

## Deliverables

- `docs/design/shuri-r1-chromium-compatibility-matrix.md`
- pinned upstream revision and patch manifest
- reproducible QNX build instructions
- native surface/frame transport proof
- renderer lifecycle and IPC tests
- R1 benchmark and memory report
- license/SBOM report
- documented decision: adopt Chromium, retain WPE for R1, or defer the engine switch

## Decision gate

Adopt Berry Chromium as the R1 backend only if it can be rebuilt for the actual target, render through the actual device GPU/compositor path, meet memory and startup budgets, and pass the browser security suite. Otherwise keep Pacific WPE as the working backend and continue the port without blocking Shuri's UI and browser-service work.
