---
name: browser-performance-lab
description: Establish and improve reproducible browser startup, navigation, rendering, input, memory and stability benchmarks on Rabbit R1 and Marathon OS.
---

# Browser performance lab

## Measure before changing

Read `docs/design/shuri-browser-performance-validation.md`. Capture load timings with `apps/pacific/webview/tests/perf-run.sh`, which keeps cold and warm runs apart and records the build and device. Establish a baseline on actual target hardware before changing flags, allocators, caching, process models or graphics paths.

Record hardware revision, OS image, kernel/runtime, GPU driver, browser engine commit, Berry patch commit, compiler/linker, build type and all relevant build flags.

## Separate the pipeline

Measure, where instrumentation allows:

- process start and browser chrome readiness
- DNS, TLS, response and redirect milestones
- DOM/content milestones, script execution and layout
- first compositor-presented frame and load completion
- touch-to-scroll latency, frame pacing and dropped frames
- tab switching, back/forward and reload
- GPU buffer import, CPU copies and software fallback
- renderer memory, browser memory, descriptors, shared memory and GPU handles

Run cold-cache and warm-cache cases separately. Report sample count, median, p90/p95 and variance.

## Controlled corpus

Use local deterministic fixtures for static paint, DOM-heavy layout, JS-heavy interactions, large images, long scroll, media, storage, HTTPS redirects, downloads and private-profile cleanup. Public websites are supplemental smoke tests, not the sole benchmark.

## Optimization order

1. Profile CPU, GPU, memory, allocator, IPC and I/O independently.
2. Fix blocking UI-thread work, unnecessary copies, repeated allocations and stale surfaces.
3. Evaluate cache/memory-discard policies under real memory pressure.
4. Test ThinLTO and PGO separately with reproducible profiles.
5. Evaluate multi-process costs against security and memory requirements.
6. Re-run feature and security tests after each change.

Never disable TLS, origin isolation, web standards or security boundaries to improve a score.

## Done means

- Repeatable R1 results with raw samples and build metadata.
- No browser chrome freeze during renderer hangs or memory pressure.
- No memory, file-descriptor or GPU-handle growth during tab churn.
- Correct renderer recovery and profile cleanup.
- Unsupported features and software fallbacks are reported accurately.
