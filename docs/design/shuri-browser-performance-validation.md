# Shuri browser performance and device validation

Status: test plan and release gate, with one runner that captures load timings. No number in this document or its pull request was measured on a Rabbit R1: `main` has no R1 boot image and no QNX BSP (`devices/rabbit/r1/BRINGUP.md`), and no QNX build of Pacific. Every target number has to be measured on a named R1 hardware revision and a named OS image before it becomes a release claim.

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
- first contentful paint and first compositor-presented frame (Pacific's trace reports the first frame, and has no first-contentful-paint mark)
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

Host CI exists today (`.github/workflows/ci.yml`, `scripts/ci/build-and-test.sh`). The QNX and device jobs below do not; they are what a lab has to provide.

- Host CI runs unit tests, static checks, format, QML validation and the integration tests that run on a host.
- QNX cross-build CI is enabled only with a configured SDK and toolchain.
- Device CI runs the R1 smoke suite and stores logs, metrics and screenshots as artifacts.
- Benchmark jobs must not run concurrently on one physical R1 unless the test is designed for contention.
- Store raw samples, not only summary numbers.
- Add a nightly soak run only after the device runner is stable and has safe recovery.

## Load timing runner

Pacific's web view traces each load when `PACIFIC_TRACE_LOAD` is set (`LoadTrace` in `apps/pacific/webview/src/pacificwebview.h`). It writes to stderr the start of the load with its address, each redirect, and the time in ms from the start to the commit, to the first frame after the commit, and to the finish.

`apps/pacific/webview/tests/perf-run.sh` loads one page repeatedly in `pacific-minibrowser` with that trace on:

```sh
sh apps/pacific/webview/tests/perf-run.sh -b <build> -d <device> [-m cold|warm|both] [-r runs] [-o dir] <url>
```

- `-b` and `-d` are required. `-b` names the OS image and engine build, `-d` the model and hardware revision. The runner cannot find these out, and it refuses to run without them.
- It writes `metadata.txt` (build, device, browser path and SHA-256, `uname`, OS release, device-tree model, and every `PACIFIC_`, `WEBKIT_`, `LIBGL_`, `QSG_` and `QT_` variable set), one log and one screenshot per run, and `samples.tsv` with each run's exit status and its commit, first-frame and finish times.
- Cold and warm runs go to separate directories and separate rows. A cold run starts with empty `PACIFIC_WEB_DATA` and `PACIFIC_WEB_CACHE`. Warm runs share one pair of directories that an unmeasured priming run fills. Neither mode clears the OS page cache, the DNS cache or Qt's own caches, and every run is a new process.
- It stops with a non-zero exit when a tool or the browser is missing, when a load fails or times out, and when a log has no trace in it.
- It computes no medians and holds no thresholds. `-n` prints the metadata and the command without running anything.

It measures three of the metrics above: commit, first frame and load finish. DNS, TLS, script, layout, input, memory and frame pacing need other instrumentation.

It runs wherever `pacific-minibrowser` runs, which today is a Marathon Linux image or Pacific's host build. Run on a development host, its numbers are diagnostic only.

### What has been run

`tests/packaging/test-perf-run.sh` runs the runner against a stub browser, in CI as `Script_PacificPerfRun`. It checks the samples, that cold and warm runs do not share a cache, that the build and device are recorded, and the failures above. The runner has not been run against a real `pacific-minibrowser`, and no timing has been collected with it.
