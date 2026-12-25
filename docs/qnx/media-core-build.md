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
image 0.25.10, walkdir 2.5.0, thiserror 2.0.21, serde_json 1.0.154,
sha2 0.11.1, and photo-engine 0.1.0 and ignition-core 0.1.0 from
nitro-forge at `e353eff77905209a712443119c1d5ac2f161672f`.
`tools/qnx-probe/Cargo.lock` is that lockfile pruned to the probe's 70
packages: `crates/Cargo.lock` copied over it, then `cargo metadata` in
`tools/qnx-probe`, which keeps the locked versions and drops what the probe
does not use.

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
`reconcile` finds nothing to redo, then renders the first row through the
editor: `render_preview(id, &Edit::default(), 64)`, which decodes the photo,
scales it to 64x48 and runs photo-engine's `processPreview` on it. It checks
the preview is 64x48 and not all zero, removes the folder and prints
`MCG_QNX_PROBE_OK sqlite=<version> added=2 rows_after_reopen=2 pages=2
album=Probe preview=64x48`. Any failure prints `MCG_QNX_PROBE_FAIL <step>: <error>` and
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

photo-engine and ignition-core compile for `aarch64-unknown-qnx` as they are
at `e353eff`, with no cfg, patch or feature change in media-core: both are
pure Rust (serde, serde_json, thiserror; no build script, no C code), and nothing in
them is gated on `target_os`.

media-core, `libmarathon_media_core.rlib` (workspace `release-unwind`
profile, compiled, not linked): 2,777,844 bytes, SHA-256
`a279f7570ea52c537a8a0bf2dcdf923feb3fd8b75af457d69b1c9195c561e1a0`. Both
script runs, `sdp` and `bundled`, produced this hash.

Probe, `mcg-qnx-probe`:

| Variant | NEEDED | Unstripped | Stripped |
| --- | --- | --- | --- |
| SDP SQLite | libsqlite3.so.1, libgcc_s.so.1, libc.so.6, libm.so.3 | 2,364,648 B | 1,778,168 B |
| bundled SQLite | libgcc_s.so.1, libc.so.6, libm.so.3 | 4,335,232 B | 3,596,280 B |

SHA-256:

| File | SHA-256 |
| --- | --- |
| probe, SDP SQLite | `bdc6834e462cf2ccdbe18f53df19b28f54f10e27c39d4863889078d58833cc4b` |
| probe, SDP SQLite, stripped | `d4b170900b7bd5a7dbc5ee0392387e88dbd3489b3a10d3e4d93764f7c0e074bb` |
| probe, bundled SQLite | `4d69badf40a20201bfb5de6d09374b3516fe07c76728782122164b602bb88100` |
| probe, bundled SQLite, stripped | `20862b255b29038ab10dc096fc8430b7a77d2b0f2b3fdb2e742642ae8486a000` |

Both probes: `ELF 64-bit LSB pie executable, ARM aarch64, version 1 (SYSV),
dynamically linked, interpreter /usr/lib/ldqnx-64.so.2`; `BIND_NOW`,
`FLAGS_1: NOW PIE`, `GNU_RELRO`, non-executable `GNU_STACK`. `.comment` holds
the GCC and rustc strings above. Stripped with `ntoaarch64-strip -o`. The
unstripped probes each hold 162 symbols naming `photo_engine`, so the editor
path is linked in, not dropped as dead code.

`scripts/ci/check-media-core-deps.sh` passes (69 crates for the QNX target,
none of zbus, async-io, polling, rustix, socket2, inotify). The probe's QNX
tree has 72 crates (75 with `bundled`) and none of them either.

## What ran and what did not

| Step | Result |
| --- | --- |
| media-core rlib for `aarch64-unknown-qnx`, `release-unwind` | compiled (not linked) |
| probe linked by qcc, SDP SQLite | linked |
| probe linked by qcc, bundled SQLite | linked |
| `file`, `readelf -d`, `readelf -l`, `readelf -p .comment`, `strip` | ran, output above |
| `qx` with `-o /tmp/...` (outside `QX_ROOTS`) | refused, `qx: refusing output outside QX_ROOTS`, exit 1, nothing written |
| Probe on macOS (host debug build, `cargo run --locked`, system SQLite) | `MCG_QNX_PROBE_OK sqlite=3.54.0 added=2 rows_after_reopen=2 pages=2 album=Probe preview=64x48`, exit 0 |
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

## Record store (2026-12-25)

The probe now also keeps its JPEG in the R1 record store
(`crates/marathon-media-core/src/record.rs`): it formats a 400-sector
`FileDevice`, imports the photo through `Library::import`, drops the store,
mounts the file again and reads the bytes back. The macOS run prints
`MCG_QNX_PROBE_OK sqlite=3.54.0 added=2 rows_after_reopen=2 pages=2
album=Probe preview=64x48 record_store=1 photos_left=19`.

`scripts/qnx/build-media-core.sh sdp` with the record store in the tree:
both steps compiled and the probe linked (same toolchain and SDP as above).
`tools/qnx-probe/Cargo.lock` gained the `libc` dependency media-core
already declared; `--locked` refused the old lockfile before this change.

| File | SHA-256 |
| --- | --- |
| media-core rlib, `release-unwind` | `d87bc48a5e6f918ada910236061a337c2e1007d35d77b90b73e04a045061f5e5` |
| probe, SDP SQLite | `a4d1268f4bd4c2d44b89fb3cd585008cd1ec3f74dba3e9f736311694813a1c9a` |

Nothing ran on QNX.
