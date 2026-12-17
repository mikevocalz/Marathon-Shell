# Chromium ARM64 QNX bring-up

The baseline is [Berry v3](https://github.com/sw7ft/chromium-for-bb10/tree/c564cf29ec74e01fbafcabba31a1fc5b51741a4b), Chromium 120, with [the corresponding V8 revision](https://github.com/v8/v8/tree/6372efd0ead5d2da7296c9aa02c9bebce4ae7ff4). The R1 uses an AArch64 QNX SDP 8 toolchain. The BB10 ARM build and its binaries cannot be installed on this target.

Run these commands from the QNX project root on a Linux x86-64 build host with the QNX SDP environment sourced. Use a new directory on the build drive.

```sh
bash chromium/prepare-v8.sh "$OUT/engine"
JOBS=4 bash chromium/build-v8.sh "$OUT/engine"
```

The first script prepares a subset of the tree for standalone V8 and the parser test. Build-v8 generates the graph, builds the base library and host Torque, links the platform test and requests v8_monolith. The engine configuration is jitless and excludes WebAssembly. The archive build is experimental. It does not install a browser.

Run berry/v8/out/r1/renderer-probe/check-platform on AArch64 QNX. It checks stack bounds on two threads, thread IDs, page size and all 2,231 generated Blink entity names using the upstream search code. The test header adapter replaces dependencies on the rest of Blink for this probe only. This verifies a small part of the parser and V8 platform layer. It does not run a V8 isolate or the full Blink renderer. The shell keeps page scripts out of the React Native Hermes runtime.

Full Blink requires a separately populated Chromium dependency tree including Skia, ANGLE and the pinned V8 sources. Before any public deployment the old Chromium baseline also needs security updates, renderer isolation and a supported update path.

The experimental blink-args.gn records the AArch64 configuration used with a populated tree. In that tree, use GN with --root-target=//third_party/blink/renderer/core:core, then request third_party/blink/renderer/core:core from Ninja. GN generated 21,629 targets in the development tree. Graph generation does not establish that those targets compile.

For the full Chromium tree, apply allocator-qnx.patch to the pinned Berry checkout before compiling. The patch uses QNX dladdr for module offsets instead of the Linux process maps, keeps Chromium's existing /dev/urandom path for random data and includes the C++ declaration for std::nullptr_t. All three affected objects compiled under the QNX ARM64 Chromium flags. The standalone V8 build does not require this additional patch.
