# QNX service compatibility probe

This standalone workspace checks a subset of the service APIs used by pilotd and websearch. It does not change their dependency graphs. The probe maps a private page, makes it read-only, resolves getpid in the current process, waits for a timer, sends four bytes over TCP loopback and shuts down the runtime.

From this directory, run

```sh
rustup toolchain install 1.101.0 --profile minimal --component rust-src
cargo +1.101.0 run --locked
RUSTC_BOOTSTRAP=1 cargo +1.101.0 check --locked -Zbuild-std=std,panic_abort --target aarch64-unknown-qnx
```

The host run tests behavior. The cross-check type-checks QNX paths without linking. For a device run, source the QNX 8 SDP and configure an ARM64 qcc linker with the socket library. Replace check with build in the second cargo command and copy target/aarch64-unknown-qnx/debug/marathon-qnx-service-probe to the image. Provide loopback, the dynamic loader and the image's random service. Require exit zero and MARATHON_SERVICE_PROBE_OK under a supervisor timeout. Repeat on Pi 400 and R1 before migrating services.

## Why these revisions

| Dependency | QNX build issue reproduced with registry packages |
| --- | --- |
| libloading | Missing RTLD constants |
| socket2 | IPv6 socket constants and IovLen |
| mio | Missing selector and waker |
| tokio | Missing Unix peer credential implementation |
| memmap2 and libc | Mapping advice needs MADV constants from the QNX libc branch |

Only this test uses the 0.2.190 QNX libc port. Keep the main workspace and media probe on their own locks. Review each port update against the host and target checks. This probe does not establish process, signal, D-Bus, device IPC or application support.
