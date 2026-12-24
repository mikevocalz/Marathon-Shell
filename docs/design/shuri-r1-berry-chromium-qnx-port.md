# Shuri R1: Berry Chromium / QNX port plan

Status: investigation. Nothing here has been built or run by this project. The upstream facts below were read from the upstream repositories on 2026-12-24 at the commits named. No Berry binary runs on the Rabbit R1, and `main` has no R1 QNX image to try one on (`devices/rabbit/r1/BRINGUP.md`).

## Upstream

Two repositories, both by `sw7ft`:

| Repository | What it holds | Branches (commit on 2026-12-24) |
| --- | --- | --- |
| https://github.com/sw7ft/chromium-for-bb10 | The engine: a Chromium tree with the QNX/BB10 port in it | `berry-v3`, `berry-v3-mp-experiment` and `qnx-bb10-v3`, all three at `c564cf29ec74e01fbafcabba31a1fc5b51741a4b`; `qnx-bb10` at `f5b1bc9e642d`; `main` at `e65c616e6c83` |
| https://github.com/sw7ft/berry-browser | The product page and the `.bar` releases. Its README says it is "the promo + release hub, not the Chromium tree". | `main` only (`fd403612a563`) |

The three V3 branch names pointed at one commit when read. A branch name is not a dependency: pin `c564cf29ec74e01fbafcabba31a1fc5b51741a4b`, or whichever commit is chosen later, by SHA.

## What the port is, from its own documents

All paths are in `sw7ft/chromium-for-bb10` at `c564cf29ec74`.

| Fact | Source |
| --- | --- |
| Chromium 120.0.6099.234 | `chrome/VERSION` |
| Built as one static `content_shell`, `target_os = "qnx"`, `target_cpu = "arm"`, `ozone_platform = "qnx_screen"` | `deploy/berry-browser-status.md`, "GN args" |
| The binary is ELF 32-bit ARM for "QNX 8.0.0 / ARMv7-A", tested on a BlackBerry Passport with OS 10.3.x | `deploy/README.md` |
| Cross-compiled with host Clang 17 against the BB10 NDK 10.3.1.995 and a GCC 9.3 libstdc++ | `deploy/berry-browser-status.md` |
| Runs with `--single-process --no-zygote --no-sandbox`. Browser and renderer share one process. | `deploy/README.md`, `deploy/HARDENING.md` |
| Multi-process is tier 6 of 8 in its re-enablement plan: "`posix_spawn` launcher wired; blocked on tier 4" | `deploy/HARDENING.md` |
| On BB10, `sendmsg()` with `SCM_RIGHTS` drops part of a payload larger than a page while reporting it sent. The port works around it by capping descriptor-bearing writes at 2048 bytes. | The `IS_QNX` block in `mojo/core/channel_posix.cc`; measured by `deploy/qnx-socket-probe.c` |
| GPU path: EGL 1.4 and an ES2 context on the Passport's Adreno 330, presented with `eglSwapBuffers`. Software path: `screen_post_window`. | `deploy/GPU_EGL_NOTES.md` |
| The device has no system CA store; the port ships `cacert.pem` and has an optional `--ignore-certificate-errors` | `deploy/HARDENING.md` |
| Several `std::string` functions miscompile on that toolchain and are patched by hand in the tree | `QNX_BB10_STATUS.md`, items 3, 4 and 8 |
| ThinLTO and PGO, with the profile collected on a Passport | `deploy/THINLTO.md`, `deploy/PGO.md`, and the `berry-browser` README |

The `berry-browser` README calls the product "beta software under active development".

"QNX 8.0.0" in those documents is the QNX Neutrino kernel version inside BlackBerry 10. It is not QNX SDP 8.0: the version numbers coincide and nothing else is implied by them.

## What does not carry over to the R1

- **Architecture.** The port is 32-bit ARMv7. The R1's SoC is a MediaTek MT6765, the Helio P35 (the Rabbit kernel tree linked from `devices/rabbit/r1/BRINGUP.md` is `android_kernel_rabbit_mt6765`). MediaTek lists its CPU as eight Arm Cortex-A53 cores, which are 64-bit. [7] No Berry binary can be used, and the port's `target_cpu = "arm"` build has not been shown to build for `arm64`. Not read from a device here.
- **GPU.** The port's EGL path was written and tuned against the Adreno 330 driver in BB10 (forced ES2 context, `EGL_NV_post_sub_buffer` disabled, a custom vsync provider). MediaTek lists the Helio P35's GPU as an IMG PowerVR GE8320. [7] Whether a QNX driver for it exists in the R1 image is unverified.
- **Toolchain and libc.** The BB10 NDK is not the SDK an R1 image is built with. The hand patches for `std::string` miscompiles are specific to the BB10 toolchain and may be unnecessary or wrong elsewhere.
- **Process model.** The port has not run multi-process. Shuri's security requirements need a renderer in its own process (`docs/design/shuri-r1-browser-architecture.md`), so the port's working configuration does not meet them on any device.
- **Benchmarks.** The upstream performance numbers are from a Passport. None applies to the R1.

## What Chromium needs from the OS

| Need | Where Chromium 120 does it | QNX facility | Status on the R1 image |
| --- | --- | --- | --- |
| Start a child process | `base/process/launch_posix.cc` (`fork` + `exec`) | `posix_spawn()` exists. `fork()` exists, and QNX's documentation says to call it only from single-threaded processes. [1][2] | Unverified. Upstream wired `posix_spawn` and never ran it. |
| Pass file descriptors between processes | `mojo/core/channel_posix.cc` (`sendmsg` with `SCM_RIGHTS`) | Unverified. No QNX documentation page for `SCM_RIGHTS` was found, and upstream measured a `sendmsg()` fault with it on BB10 (above). | Unverified |
| Shared memory | `base/memory/platform_shared_memory_region_posix.cc` | `shm_open()` and `mmap()`. QNX also has `shm_create_handle()`, which gives one named process a single-use handle to a shared memory object without a public path. [3][4] | Unverified |
| Renderer sandbox | `sandbox/linux` (namespaces, seccomp-bpf) | Neither exists on QNX. Upstream runs `--no-sandbox`. A QNX sandbox would have to be designed. | Not available |
| A window and a GL context | Ozone (`docs/ozone_overview.md`), upstream's `ui/ozone/platform/qnx_screen` | Screen windows with EGL: `screen_create_window()`, `SCREEN_USAGE_OPENGL_ES2`, `eglCreateWindowSurface()` on the Screen window. [5] | Unverified |
| Give the page's frames to another process's scene | Not in upstream: `content_shell` owns its window | Screen streams: a producer posts buffers and a consumer in another process acquires them with `screen_consume_stream_buffers()`. [6] | Unverified. Whether Qt Quick on the R1 can import a Screen buffer as a texture without a copy is unknown. |
| Trusted CA certificates | `net/cert` | Unverified | Unverified |

- [1] https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/p/posix_spawn.html
- [2] https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/f/fork.html
- [3] https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/s/shm_create_handle.html
- [4] https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.prog/topic/shared_memory_handles.html
- [5] https://www.qnx.com/developers/docs/8.0/com.qnx.doc.screen/topic/manual/cscreen_rendering-hardware-opengles.html
- [6] https://www.qnx.com/developers/docs/8.0/com.qnx.doc.screen/topic/manual/cscreen_resource_sharing-streams.html
- [7] https://www.mediatek.com/products/smartphones/mediatek-helio-p35

The QNX links are to the SDP 8.0 documentation. Which QNX release the R1 image is built from is itself unrecorded; if it is another release, read that release's pages before relying on any row.

## Porting rules

- Pin the Chromium tree by commit SHA. Never build from a branch name.
- Keep the QNX changes as a patch series over a named Chromium tag, so each can be reviewed and dropped.
- Rebuild everything for the R1's ABI. No BB10 binary, library or profile is reused.
- Do not ship `--no-sandbox`, `--single-process`, `--ignore-certificate-errors` or a bundled `cacert.pem` that replaces the system store. Each is a bring-up aid upstream and a gate failure here.
- Take ThinLTO and PGO only after measuring them on the R1, with a profile collected on the R1.
- Keep the third-party notices Chromium generates, and record the SHA of every patch.
- A Linux-only dependency on the QNX path needs a QNX implementation or a compile-time exclusion.

## First slice

Each step has a row in `docs/design/shuri-r1-chromium-compatibility-matrix.md` that says how to check it.

1. `content_shell` builds for the R1's target and starts on the R1.
2. One renderer runs in its own process.
3. A local page and an HTTPS page load, and a page with an invalid certificate is refused.
4. A frame reaches the display through Screen and the GPU.
5. The frame is shown inside the Qt Quick host with no CPU readback.
6. Touch, scroll and text entry reach the page.
7. The host receives URL, title, progress and renderer termination.
8. Closing the tab leaves no child process, descriptor or Screen buffer behind.

Tabs, downloads, media and WebGL come after the eight pass.

## Decision

Adopt Chromium as the R1 backend when every gate row of the matrix passes on a named R1 image. Until then Pacific's WPE view is the browser's engine wherever it runs, and the UI and Rust work do not wait on the port.
