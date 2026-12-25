# marathon-media-core on QNX 8 (aarch64)

Build record of 2026-12-25 for `crates/marathon-media-core` and its probe
`tools/qnx-probe` on `aarch64-unknown-qnx`, linked with the QNX SDP's `qcc`.
Both link. Nothing ran on QNX: no device was used, and the build container has
no QNX emulator or VM.

## Toolchain

| | |
| --- | --- |
| rustc | 1.99.1 (58cf8f9c3 2026-10-13) (Homebrew), commit 58cf8f9c35b355199727627d07ae34a4e2846d67, `rust-src` installed |
| cargo | 1.99.1 (5f94df478 2026-08-27) (Homebrew) |
| Target | `aarch64-unknown-qnx` (tier 3, "ARM64 QNX SDP 8.0+"). std built from source: `RUSTC_BOOTSTRAP=1 -Zbuild-std` |
| QNX SDP | 8.0.5 (`qsc_install_packages.list`: "Base qnx800 -- 8.0.5"; qcc package `com.qnx.qnx800.host.linux.x86_64.qcc/8.0.0.00121T202510081309L`) |
| GCC | `ntoaarch64-gcc (QNX8.0.0-rfe1c11236e8a392fdc575fe111bbc8aa4f10d82b-500) 12.2.0`, driven as `qcc -Vgcc_ntoaarch64le` |
| SDP SQLite | 3.50.4 (`target/qnx/usr/include/sqlite3.h`), `target/qnx/aarch64le/usr/lib/libsqlite3.so.1` |
| Bundled SQLite | libsqlite3-sys 0.39.1 (SQLite 3.54.1), compiled by qcc through cc-rs |
| Host | macOS (arm64). SDP host tools ran in a Linux x86_64 container from image `qnx805-img`, SDP mounted read-only at `/work/qnx800`, qcc licence in `/root/.qnx/license` |

The crate versions are those of `crates/Cargo.lock`: rusqlite 0.41.1,
image 0.25.10, walkdir 2.5.0, thiserror 2.0.21. `tools/qnx-probe/Cargo.lock`
is that lockfile pruned to the probe's 53 packages.

## What is built

1. `marathon-media-core` from the `crates/` workspace with its
   `release-unwind` profile (`panic = "unwind"`, thin LTO) and
   `-Zbuild-std=std,panic_unwind`. This is the shipping configuration: the C
   ABI crate `marathon-media-core-capi` refuses to build with
   `panic = "abort"`, so apps link media-core under unwind. Normal
   dependencies only. Output: `libmarathon_media_core.rlib`. The rlib is
   compiled, not linked: nothing in this build links it into an executable,
   and its hash below is of the compiled library.
2. `tools/qnx-probe`, an executable with its own `[workspace]` and lockfile, so
   media-core's dev-dependencies stay out of the build (`tempfile` pulls
   `rustix`, which has no QNX backend). It takes media-core as a path
   dependency, so cargo compiles media-core again for the probe, under the
   probe's release profile with `panic = "unwind"` and
   `-Zbuild-std=std,panic_unwind`, the same panic strategy as step 1. `qcc`
   links the probe, media-core included.

The probe creates a folder under `std::env::temp_dir()`, writes a 160x120 PNG
and JPEG into `Pictures/Probe/`, opens a `Library` on a file database there,
runs `walk`, `reconcile` and `add`, checks that `add` inserted exactly 2 rows
and that `items(Kind::Photo, None)` returns both photos with their sizes and a
non-empty thumbnail file each, drops the library and reopens the database. It
then pages through `query(&Query::default(), from, 1)`: one row per page,
following each page's `next` cursor, expecting 2 pages, a cursor after the
first and none after the second, and two different rows. It checks that
`reconcile` finds nothing to redo, removes the folder and prints
`MCG_QNX_PROBE_OK sqlite=<version> added=2 rows_after_reopen=2 pages=2
album=Probe`. Any failure prints `MCG_QNX_PROBE_FAIL <step>: <error>` and
exits 1.

## Commands

```sh
export CARGO_HOME=<cache dir> QNX_BUILD_DIR=<scratch dir>
export QX_CONTAINER=<SDP container>
QNX_TARGET=/work/qnx800/target/qnx \
scripts/qnx/build-media-core.sh sdp       # probe links libsqlite3.so.1
scripts/qnx/build-media-core.sh bundled   # probe compiles SQLite with qcc
```

The script sets, for the target:

```sh
RUSTC_BOOTSTRAP=1
CC_aarch64_unknown_qnx=$QNX_TOOLS/qcc
CXX_aarch64_unknown_qnx=$QNX_TOOLS/qcc
AR_aarch64_unknown_qnx=$QNX_TOOLS/ntoaarch64-ar
CARGO_TARGET_AARCH64_UNKNOWN_QNX_LINKER=$QNX_TOOLS/qcc
SQLITE3_LIB_DIR=$QNX_TARGET/aarch64le/usr/lib      # sdp only
SQLITE3_INCLUDE_DIR=$QNX_TARGET/usr/include        # sdp only
```

and runs:

```sh
CARGO_TARGET_DIR=$QNX_BUILD_DIR/workspace cargo build --locked --profile release-unwind \
  --manifest-path crates/Cargo.toml -p marathon-media-core \
  -Zbuild-std=std,panic_unwind --target aarch64-unknown-qnx \
  --message-format=json-render-diagnostics
CARGO_TARGET_DIR=$QNX_BUILD_DIR/probe-$variant cargo build --locked --release \
  --manifest-path tools/qnx-probe/Cargo.toml [--features bundled] \
  -Zbuild-std=std,panic_unwind --target aarch64-unknown-qnx
```

The script takes the rlib's path from cargo's artifact message for that build
and stops if it names anything other than one rlib.

On macOS the SDP has no host tools. With `QX_CONTAINER` set and `QNX_TOOLS`
unset, the script writes shims for `qcc`, `ntoaarch64-ar`,
`ntoaarch64-readelf` and `ntoaarch64-strip` that call `scripts/qnx/qx`. `qx`
copies the input files named on the command line into the container at the
same absolute paths (tar over `docker exec`), runs the tool there after
sourcing `qnxsdp-env.sh`, and copies the `-o` output, or the `ar` archive,
back. It does not change the container's mounts. It also copies `@file`
response files that sit under `QX_ROOTS`, refuses (exit 1) any output outside
`QX_ROOTS`, and exits 1 and removes its temp file if a copy back fails. It
needs bsdtar as `tar`, which macOS has.

`CC` must be `qcc`, not `ntoaarch64-gcc`: cc-rs passes qcc's
`-Vgcc_ntoaarch64le_cxx` for this target, and gcc stops with
`unrecognized command-line option '-Vgcc_ntoaarch64le_cxx'`.

## Results

media-core, `libmarathon_media_core.rlib` (workspace `release-unwind`
profile, compiled, not linked): 1,922,882 bytes, SHA-256
`332137bb4f21f7d510949af179e623dc7c53d86d98d97bd1b8108dc5ff1b20ad`. Both
script runs, `sdp` and `bundled`, produced this hash.

Probe, `mcg-qnx-probe`:

| Variant | NEEDED | Unstripped | Stripped |
| --- | --- | --- | --- |
| SDP SQLite | libsqlite3.so.1, libgcc_s.so.1, libc.so.6, libm.so.3 | 1,912,120 B | 1,430,008 B |
| bundled SQLite | libgcc_s.so.1, libc.so.6, libm.so.3 | 3,878,184 B | 3,244,024 B |

SHA-256:

| File | SHA-256 |
| --- | --- |
| probe, SDP SQLite | `05bddb1a3b4f131a8736ff0dfa2dcab11fe90bb4d3add52c0a16770c259c6299` |
| probe, SDP SQLite, stripped | `0bc81658618b976b2e2a652d3996e0b6bbfb8d7676089a695e2e5e8eaee0a0ce` |
| probe, bundled SQLite | `42109cf18bc24041989a0255187a9000c1b0136979324c4b0917e91009631116` |
| probe, bundled SQLite, stripped | `cb64cda665c8e475a3a050f6b9e5c511351a52d0ab0a876fd795961f88976413` |

Both probes: `ELF 64-bit LSB pie executable, ARM aarch64, version 1 (SYSV),
dynamically linked, interpreter /usr/lib/ldqnx-64.so.2`; `BIND_NOW`,
`FLAGS_1: NOW PIE`, `GNU_RELRO`, non-executable `GNU_STACK`. `.comment` holds
the GCC and rustc strings above. Stripped with `ntoaarch64-strip -o`.

`scripts/ci/check-media-core-deps.sh` passes (47 crates for the QNX target,
none of zbus, async-io, polling, rustix, socket2, inotify). The probe's QNX
tree has 50 crates and none of them either.

## What ran and what did not

| Step | Result |
| --- | --- |
| media-core rlib for `aarch64-unknown-qnx`, `release-unwind` | compiled (not linked) |
| probe linked by qcc, SDP SQLite | linked |
| probe linked by qcc, bundled SQLite | linked |
| `file`, `readelf -d`, `readelf -l`, `readelf -p .comment`, `strip` | ran, output above |
| `qx` with `-o /tmp/...` (outside `QX_ROOTS`) | refused, `qx: refusing output outside QX_ROOTS`, exit 1, nothing written |
| Probe on macOS (host debug build, `cargo run`, system SQLite) | `MCG_QNX_PROBE_OK sqlite=3.54.0 added=2 rows_after_reopen=2 pages=2 album=Probe`, exit 0 |
| Probe on QNX | not run. The QNX binaries cannot run anywhere in this setup: the container has no `qemu-system-aarch64`, `qemu-aarch64` or `qvm`, and no binfmt handler for QNX binaries. No device was used |

Running the probe needs a QNX 8 aarch64 target with `libsqlite3.so.1` (the
SDP variant) and a writable temp directory.

## Reproduce

1. A Linux x86_64 container with the SDP 8.0.5 at `/work/qnx800` and a valid
   licence in `/root/.qnx/license`, for example
   `docker run -d --name <name> -v <sdp install>:/work:ro qnx805-img sleep infinity`.
   On colima only directories under `$HOME` can be bind-mounted; `qx` moves
   build files with tar instead.
2. Homebrew or rustup Rust 1.99.1 with `rust-src`.
3. Run the two commands under [Commands](#commands). `CARGO_HOME` and
   `QNX_BUILD_DIR` must sit under `QX_ROOTS`, which the script sets to the
   repository, `QNX_BUILD_DIR`, `CARGO_HOME` and the Rust sysroot.
4. Compare `shasum -a 256` of the outputs with the tables above. The hashes
   hold for the same compiler, SDP, lockfile and absolute paths; rustc embeds
   paths.
