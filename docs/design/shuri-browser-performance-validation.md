# Shuri browser performance and device validation

Status: test plan and release gate. All target numbers must be measured on a named Rabbit R1 hardware revision and named QNX image before they become release claims.

## Measurement principles

- Measure on actual Rabbit R1 hardware; host desktop results are diagnostic only.
- Record device revision, QNX image, kernel/runtime, GPU driver, engine commit, Berry patch commit, compiler, linker, GN/CMake arguments and build type.
- Separate network time from DNS, TLS, response, HTML parse, script execution, layout, paint and first-present time where instrumentation permits.
- Report median, p90 and p95 across repeated runs. Include sample count and variance.
- Run cold-cache and warm-cache cases separately.
- Keep test pages and network conditions fixed. Do not compare unrelated pages or different Wi-Fi conditions.
- Never claim a Berry benchmark percentage applies to R1 until reproduced there.

## Required metrics

### Startup and navigation

- cold browser process start to interactive chrome
- warm browser open
- URL submission to navigation start
- DNS/TLS/response milestones
- first contentful paint and first compositor-presented frame
- page load complete and time-to-interactive
- back/forward and reload latency
- tab switch latency

### Rendering and input

- frame pacing and dropped frames during scroll
- touch-to-scroll response latency
- input/IME focus and first text insertion
- resize/orientation recovery time
- GPU composition vs software fallback time
- surface allocation and frame transport cost

### Memory and stability

- browser process RSS/PSS and renderer memory
- peak memory on media-heavy and script-heavy pages
- memory after closing tabs and after repeated navigation
- file descriptors, shared memory handles and GPU buffers per tab
- renderer crash rate and recovery time
- shell responsiveness during renderer OOM or forced termination
- 30-minute and 2-hour soak tests

### Feature compatibility

- JavaScript and modern DOM
- cookies, local storage, IndexedDB and session storage
- HTTPS, redirects, certificate errors and mixed content
- forms, selection, clipboard, IME and accessibility
- downloads and safe filenames
- video/audio and media controls
- WebGL/canvas and GPU fallbacks
- popup/new-window handling
- private profile isolation and cleanup
- permissions and external protocol policy

## Benchmark corpus

Keep a small deterministic corpus under a documented test harness:

1. local static HTML/CSS page (paint baseline)
2. DOM-heavy page (layout and script)
3. JS-heavy interaction benchmark
4. large image page (decode/cache/memory)
5. long scrolling page (input/frame pacing)
6. media playback test (codec and GPU)
7. IndexedDB/local storage persistence test
8. HTTPS redirect and certificate validation fixtures
9. popup/download fixture
10. private-mode cleanup fixture

Use local fixtures for repeatability. Public sites can be supplemental smoke tests but must not be the only benchmark corpus.

## Optimization sequence

1. Establish baseline before changing flags.
2. Instrument the page lifecycle and surface pipeline.
3. Profile CPU, GPU, memory, allocator and IPC separately.
4. Fix unnecessary copies, repeated allocations, blocking UI-thread work and stale surfaces.
5. Test Chromium ThinLTO and PGO independently, preserving symbols in diagnostic artifacts.
6. Tune cache and memory discard policies with memory-pressure tests.
7. Evaluate multi-process isolation against process startup and memory costs.
8. Re-run all feature and security tests after each optimization.

Do not optimize by disabling web standards, TLS checks, site isolation or security boundaries.

## Release gates

- No known crash or renderer hang that freezes the browser chrome.
- No private-mode persistence after session close.
- No TLS validation bypass.
- No unbounded renderer restart loop.
- No reproducible growth in memory, descriptors or GPU handles across tab churn.
- Navigation and scroll remain usable under CPU and memory pressure.
- R1 results and limitations are published with build metadata.
- Unsupported capabilities are shown accurately in product UI.
- Regression tests cover all fixed defects.

## CI and hardware lab

- Host CI runs deterministic unit tests, static checks, format, QML validation and host-compatible integration tests.
- QNX cross-build CI is enabled only with a configured SDK/toolchain.
- Device CI runs the R1 smoke suite and stores logs, metrics and screenshots as artifacts.
- Benchmark jobs must not run concurrently on one physical R1 unless the test is designed for contention.
- Store raw samples, not only summary numbers.
- Add a nightly soak run only after the device runner is stable and has safe recovery.

## Commands to wire into the repository

Use the repository's actual scripts and CMake presets after inspecting current CI. Do not add guessed commands to the workflow. The implementation PR must document the exact commands that ran and the tests that could not run without the R1 or QNX SDK.


## Existing instrumentation

Pacific's `PACIFIC_TRACE_LOAD=1` instrumentation records navigation start, commit, first painted native frame and load finish. Use `apps/pacific/webview/tests/perf-run.sh` to capture repeatable runs on host and R1. The runner records environment metadata and full traces; it does not invent pass thresholds or claim device results.
