# MarathonOS security release gates

Policy: a MarathonOS release candidate is not security-accepted until every
applicable gate below has reproducible evidence for each supported device class.
A written design, a host-only test, or an open pull request is not evidence that
the shipped image enforces the control.

Each gate carries a **Today** line: what in this repository checks it now, by
file, test or CI job, or "not yet enforced" when nothing does. A gate with a
host test still needs the device evidence in section 6. Update the line in the
change that adds or removes a check.

CI jobs named below: `build-and-test` (`.github/workflows/ci.yml`: ctest, which
runs `cargo test` for `crates/` as `Rust_Crates`, then `cargo clippy -D
warnings`), `format-check` (`.github/workflows/format.yml`), the `Release
gate` step of `.github/workflows/image.yml`, which runs
`scripts/check-release-image.sh` on each built image, and the four jobs of
`.github/workflows/security.yml`, which run on every pull request, on pushes to
`main` and each Monday: `Secrets (gitleaks)`, `Dependencies (OSV)`, `Workflows
(zizmor)` and `CodeQL`. What each one checks and misses is in
`docs/security/README.md`.

## 1. App confinement (release blocking)

- [ ] Marathon QML and WebKit apps start only inside the intended bwrap
  namespaces, mount layout, network namespace and private runtime directory.
  - Today: partly. `Policy::resolve` in
    `crates/marathon-shell-native/src/sandbox.rs` refuses every launch when no
    `bwrap` is in an absolute `PATH` directory, and
    `a_missing_bubblewrap_refuses_the_launch` and
    `only_one_disables_the_sandbox` test that in `build-and-test`.
    `--unshare-net` is passed only for an app without the `network`
    permission. No test starts an app under bwrap and inspects its namespaces
    or mounts.
- [ ] seccomp installation is fail-closed: if the filter cannot be installed,
  the app runner exits before loading Qt or app code.
  - Today: enforced in the app runner since
    [PR #51](https://github.com/mikevocalz/Marathon-Shell/pull/51). When the
    filter cannot be installed the runner exits with status 77, and
    `an_app_does_not_start_without_the_filter` covers it. Not checked on a
    device.
- [ ] Every supported kernel is checked for `CONFIG_SECCOMP_FILTER`; device
  images that lack it must not silently run apps without seccomp.
  - Today: not yet enforced. `docs/KERNEL_CONFIG.md` asks for the option. No
    script or CI job reads the kernel configs in `packaging/packages/linux-*`
    or the running kernel.
- [ ] Landlock capability is detected and its effective ABI recorded. Where
  unsupported, the release evidence must show the remaining bwrap/seccomp
  boundary and the explicitly accepted residual risk; never claim Landlock
  coverage on kernels that do not provide it.
  - Today: not yet enforced. The runner
    (`crates/marathon-app-native/src/confine.rs`) logs `Landlock not enforced`
    or `no Landlock: <error>` under `sandbox` and starts the app. Nothing
    records the effective ABI per device.
- [ ] Negative tests prove that forbidden syscalls, filesystem writes, device
  access, namespace creation and cross-app process access are denied.
  - Today: partly covered. One test confines a process and tries a denied
    syscall (`request_key`), added in PR #51. Filesystem writes, device access, namespace creation and
    cross-app process access have no negative test.
- [ ] `MARATHON_DISABLE_SANDBOX=1` is unavailable in production images or is
  guarded by a development-only build/boot policy with visible audit logging.
  - Today: not yet enforced. The variable disables the sandbox in any image;
    `Policy::resolve` accepts it with no build or boot condition.
- [ ] Pool-spare adoption proves that the adopted runner receives only the
  destination app's data/cache roots, network policy, D-Bus proxy and Wayland
  security context; no pre-adoption broad parent access survives.
  - Today: not yet enforced. `docs/SECURITY_MODEL.md` lists the spare's bind
    of the parent `marathon-apps` data and cache directories and its shared
    network as a gap. `poolRunnerGetsItsAppOnAdoption` in
    `tests/shell/test_securitycontext.cpp` covers the Wayland identity only.

## 2. Identity, IPC and permissions (release blocking)

- [ ] Wayland security-context identity is bound to the shell-launched app and
  cannot be changed by `xdg_toplevel.app_id` or a client-created context.
  - Today: implemented in `shell/src/wayland/securitycontextv1.cpp` and tested
    on the host by `tests/shell/test_securitycontext.cpp`
    (`shellListenerTagsAndRestrictsClients`) in `build-and-test`. Not checked
    on a device image.
- [ ] Privileged Wayland globals remain hidden from sandboxed clients; tests
  cover capture, input injection, clipboard, lock/session and output control.
  - Today: partly. `privilegedInterfaces` and
    `shellListenerTagsAndRestrictsClients` in the same test file check the
    global filter. This list does not map each named category (capture, input
    injection, clipboard, lock/session, output control) to a test.
- [ ] D-Bus caller identity is resolved from trusted process state, not an
  app-supplied name or PID argument; every privileged method checks the
  declared and granted permission.
  - Today: implemented by `ipc::admit` in
    `crates/marathon-shell-native/src/ipc.rs`, which resolves the caller from
    its PID. `ipc.rs` has no test of a refused caller, and nothing checks that
    every privileged method calls `admit`.
- [ ] D-Bus proxy policies expose only documented names and methods. Add
  cross-app denial tests for dconf writes and any shared service.
  - Today: partly. `crates/marathon-shell-native/src/bus_proxy.rs` tests the
    policy in `build-and-test` (`a_sandboxed_app_reaches_only_what_its_policy_names`
    and four others). The dconf cross-app write is an open gap in
    `docs/SECURITY_MODEL.md` and has no denial test.
- [ ] Sailjail/Keel apps cannot inherit the unrestricted host runtime directory
  or unrestricted D-Bus access. If this remains unsupported, block shipping
  that app class or document a narrowly scoped exception.
  - Today: not yet enforced. `docs/SECURITY_MODEL.md` lists it as a gap:
    `marathon-keel-host` binds the whole `$XDG_RUNTIME_DIR` and `/run/dbus`
    with no proxy.
- [ ] App manifests default to no privileged permissions. Permission changes
  require owner confirmation and are revocable.
  - Today: described in `docs/PERMISSION_GUIDE.md`. No test is named here as
    its evidence, so treat it as not yet enforced.

## 3. Packages, updates and boot chain (release blocking)

- [ ] Package signatures are verified before install and on update; unsigned,
  tampered, expired or wrong-origin packages are rejected.
  - Today: partly. `crates/marathon-apps/src/signature.rs` verifies minisign
    signatures, with `missing_signature_is_unsigned`,
    `tampered_archive_is_invalid` and `untrusted_key_is_refused` in
    `build-and-test`. Key revocation is implemented (`load_revoked`) without a
    test by that name. Minisign keys carry no expiry, so "expired" has no
    check. `MARATHON_ALLOW_UNSIGNED=1` (`docs/CODE_SIGNING_GUIDE.md`) is not
    blocked in production images.
- [ ] OTA metadata and payloads are signed; verification keys are rooted in
  the device trust store and rotation/revocation are tested.
  - Today: partly. `docs/OTA.md` has systemd-sysupdate verify `SHA256SUMS.gpg`
    against `/usr/lib/systemd/import-pubring.pgp` and check every payload
    against the manifest. `scripts/ota/test_marathon_ota.py` runs in
    `build-and-test` as `Ota_Publish`. Key rotation is a written procedure in
    `docs/OTA.md`; rotation and revocation have no test.
- [ ] Anti-rollback prevents installing an older vulnerable image or package
  after a security version has been committed.
  - Today: not yet enforced. Nothing records a security version. "Rollback" in
    `docs/OTA.md` means falling back to the previous slot after a failed trial
    boot, which is a different control.
- [ ] Each device class documents its secure-boot chain, verified boot state,
  firmware provenance and recovery behavior. Do not claim hardware-rooted
  secure boot on devices where the boot chain cannot prove it.
  - Today: not yet enforced. `docs/OTA.md`, "Per-device status", lists each
    boot chain and whether it can fall back. No document states the verified
    boot state or firmware provenance of any device.
- [ ] Failed verification leaves the previous known-good image bootable or
  enters a documented recovery path; power-loss tests cover update stages.
  - Today: partly. `docs/OTA.md` describes trial boots with fallback for the
    QEMU dev-sim, Raspberry Pi 5 / HackberryPi CM5, Zinwa Q25, Jolla Phone and
    Minimal Phone MP01, says the Librem 5 and PinePhone have none, and marks
    the OnePlus 6 untested. `Ota_PiInitramfsHooks` and `Ota_PiFactoryReset` run
    in `build-and-test`. There is no power-loss test.

## 4. Secrets, storage and remote access

- [ ] Private keys and credentials are not stored in app-readable config,
  logs, package assets or source-controlled files.
  - Today: partly. `Secrets (gitleaks)` scans every commit reachable from the
    branch with gitleaks' default rules and fails on a match; `.gitleaks.toml`
    allows three strings, each named with its reason. Nothing scans built images,
    logs or package assets.
- [ ] Sensitive persistent data is encrypted where the device supports it;
  key derivation, backup, recovery, rotation and device reset are tested.
  - Today: partly. `docs/ENCRYPTION.md` describes the LUKS2 data partition per
    image. `Ota_PiFactoryReset` covers the Raspberry Pi reset path on the
    host. Key derivation, backup, recovery and rotation have no test.
- [ ] Production images contain no developer SSH key, enabled sshd, default
  password or debug service. OTA publishing rejects such images.
  - Today: enforced for the SSH key, sshd and the root password.
    `scripts/check-release-image.sh` fails an image whose root password field
    is not `*`, that bakes in `authorized_keys`, or that presets sshd on, and
    `image.yml` runs it as `Release gate`. `scripts/ota/marathon-ota` refuses
    to publish an image with the developer key or sshd preset. Neither checks
    for other debug services.
- [ ] Remote connection is off by default, requires owner authentication,
  has bounded exposure and is disabled cleanly when switched off.
  - Today: partly. The release gate above proves sshd is not preset on.
    `docs/SECURITY_MODEL.md`, "Remote login over SSH", describes the rest; no
    test covers switching it on and off.
- [ ] Logs and crash dumps exclude credentials and are access-controlled.
  - Today: not yet enforced.

## 5. Build and supply-chain security

- [ ] CI runs CodeQL, secret scanning, dependency/advisory scanning, workflow
  pinning checks, Rust formatting/lints/tests and native build/test suites.
  - Today: enforced in CI. `build-and-test` and `format-check` run the Rust
    formatting, lints and tests and the native build and ctest suite.
    `security.yml` runs gitleaks, OSV-Scanner over every lockfile (exceptions
    in `osv-scanner.toml`, each with a reason and a 2027-03-31 end date),
    zizmor, which fails on an action not pinned by commit, and CodeQL for
    Actions, C/C++, JavaScript/TypeScript, Python and Rust. CodeQL reports to
    the Security tab and fails no job, so its findings need someone to read
    them.
- [ ] The security remediation and scanner hardening in
  [PR #49](https://github.com/mikevocalz/Marathon-Shell/pull/49) is merged and
  green before release.
  - Today: met once PR #49 merges with its checks green; this line was
    changed in that pull request.
- [ ] Generate an SBOM for the exact release image and app packages, including
  Rust crates, native packages, kernel modules, Qt/WebKit and bundled assets.
  - Today: not yet enforced. `image.yml` records the image's installed apk
    packages and versions (`packages.txt`), which is not an SBOM: it has no
    Rust crates or bundled assets.
- [ ] Record source commit, lockfile hashes, toolchain versions, image digest,
  package signatures and provenance attestations for each release artifact.
  - Today: partly. The `Release gate` step writes the image name,
    `IMAGE_VERSION` and commit to `gate.txt` and verifies `SHA256SUMS`. It
    records no lockfile hashes or toolchain versions, and no workflow makes a
    provenance attestation.
- [ ] Build runners use least-privilege identities, ephemeral workspaces and
  protected signing credentials. Untrusted PR code never runs with release
  signing secrets.
  - Today: partly. Every workflow sets no permissions or read-only ones at the
    top and grants write per job, and no workflow reads a repository secret
    besides `github.token`. `Workflows (zizmor)` fails on a workflow with no
    `permissions` block or one that grants write to all its jobs. The OTA
    signing key is not in GitHub: it stays in `~/.marathon-secrets/ota/gnupg`
    on the build host (`docs/OTA.md`), and no check covers that machine.
- [ ] Vulnerability intake has an owner, severity policy, remediation SLA and
  a published coordinated-disclosure path.
  - Today: partly. `SECURITY.md` sends reports to GitHub's private
    vulnerability reporting, which is enabled on this repository, and
    `docs/security/README.md` names the owner and the severity rule for a
    release. No remediation SLA is set; `SECURITY.md` says no response time
    is promised.

## 6. Required device evidence

For every supported device and kernel variant, attach:

1. Device model, firmware, kernel config and image digest.
2. Seccomp and Landlock status from the actual running app process.
3. Sandbox negative-test results for syscalls, files, devices, IPC and network.
4. Wayland identity and D-Bus permission denial test results.
5. Package signature, OTA signature, anti-rollback and recovery test results.
6. Secure-boot evidence or an explicit statement that the device cannot prove it.
7. SBOM, dependency scan, CodeQL and secret-scan reports.
8. Independent review findings, owners, severity and closure evidence.

Today: not yet enforced. The repository has no template, directory or CI step
that collects this evidence per device.

## 7. Known gaps that must remain visible

`docs/SECURITY_MODEL.md` documents these residual gaps. This checklist does
not accept them:

- dconf writer authorization across apps.
- Sailjail/Keel runtime-directory and D-Bus proxy isolation.
- Pool-spare pre-adoption directory and network scope.
- The accessibility bus is not bound into the sandbox, because unfiltered it
  would let an app read every other app's accessible text. Screen readers
  cannot see Marathon apps until it is filtered.
- Native apps run unconfined by design; treat installed native packages as
  part of the trusted OS image and do not describe them as sandboxed.
- Device-specific Landlock availability and the actual secure-boot/anti-rollback
  capabilities of each supported boot chain.

Any exception needs an owner, affected devices/app classes, compensating
controls, expiry/review date and explicit release approval. A global
sandbox-disable switch is not an acceptable exception.

## Release decision

A release is **security-ready** only when all applicable blocking gates are
checked, device evidence is attached, and no Critical/High finding remains
unowned or unmitigated. This document is an acceptance policy; it does not
claim the current main branch or any device image already passes it.

Related: [Security model](SECURITY_MODEL.md),
[Code signing guide](CODE_SIGNING_GUIDE.md), [OTA](OTA.md),
[PR #49](https://github.com/mikevocalz/Marathon-Shell/pull/49),
[PR #51](https://github.com/mikevocalz/Marathon-Shell/pull/51).
