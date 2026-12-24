# MarathonOS security release gates

**Policy:** a MarathonOS release candidate is not security-accepted until every
applicable gate below has reproducible evidence for each supported device class.
A written design, a host-only test, or an open pull request is not evidence that
the shipped image enforces the control.

## 1. App confinement — release blocking

- [ ] Marathon QML and WebKit apps start only inside the intended bwrap
  namespaces, mount layout, network namespace and private runtime directory.
- [ ] seccomp installation is fail-closed: if the filter cannot be installed,
  the app runner exits before loading Qt or app code. Merge and test the
  fail-closed change tracked in [PR #51](https://github.com/mikevocalz/Marathon-Shell/pull/51).
- [ ] Every supported kernel is checked for `CONFIG_SECCOMP_FILTER`; device
  images that lack it must not silently run apps without seccomp.
- [ ] Landlock capability is detected and its effective ABI recorded. Where
  unsupported, the release evidence must show the remaining bwrap/seccomp
  boundary and the explicitly accepted residual risk; never claim Landlock
  coverage on kernels that do not provide it.
- [ ] Negative tests prove that forbidden syscalls, filesystem writes, device
  access, namespace creation and cross-app process access are denied.
- [ ] `MARATHON_DISABLE_SANDBOX=1` is unavailable in production images or is
  guarded by a development-only build/boot policy with visible audit logging.
- [ ] Pool-spare adoption proves that the adopted runner receives only the
  destination app's data/cache roots, network policy, D-Bus proxy and Wayland
  security context; no pre-adoption broad parent access survives.

## 2. Identity, IPC and permissions — release blocking

- [ ] Wayland security-context identity is bound to the shell-launched app and
  cannot be changed by `xdg_toplevel.app_id` or a client-created context.
- [ ] Privileged Wayland globals remain hidden from sandboxed clients; tests
  cover capture, input injection, clipboard, lock/session and output control.
- [ ] D-Bus caller identity is resolved from trusted process state, not an
  app-supplied name or PID argument; every privileged method checks the
  declared and granted permission.
- [ ] D-Bus proxy policies expose only documented names and methods. Add
  cross-app denial tests for dconf writes and any shared service.
- [ ] Sailjail/Keel apps cannot inherit the unrestricted host runtime directory
  or unrestricted D-Bus access. If this remains unsupported, block shipping
  that app class or document a narrowly scoped exception.
- [ ] App manifests default to no privileged permissions. Permission changes
  require owner confirmation and are revocable.

## 3. Packages, updates and boot chain — release blocking

- [ ] Package signatures are verified before install and on update; unsigned,
  tampered, expired or wrong-origin packages are rejected.
- [ ] OTA metadata and payloads are signed; verification keys are rooted in
  the device trust store and rotation/revocation are tested.
- [ ] Anti-rollback prevents installing an older vulnerable image or package
  after a security version has been committed.
- [ ] Each device class documents its secure-boot chain, verified boot state,
  firmware provenance and recovery behavior. Do not claim hardware-rooted
  secure boot on devices where the boot chain cannot prove it.
- [ ] Failed verification leaves the previous known-good image bootable or
  enters a documented recovery path; power-loss tests cover update stages.

## 4. Secrets, storage and remote access

- [ ] Private keys and credentials are not stored in app-readable config,
  logs, package assets or source-controlled files.
- [ ] Sensitive persistent data is encrypted where the device supports it;
  key derivation, backup, recovery, rotation and device reset are tested.
- [ ] Production images contain no developer SSH key, enabled sshd, default
  password or debug service. OTA publishing rejects such images.
- [ ] Remote connection is off by default, requires owner authentication,
  has bounded exposure and is disabled cleanly when switched off.
- [ ] Logs and crash dumps exclude credentials and are access-controlled.

## 5. Build and supply-chain security

- [ ] CI runs CodeQL, secret scanning, dependency/advisory scanning, workflow
  pinning checks, Rust formatting/lints/tests and native build/test suites.
- [ ] The security remediation and scanner hardening in
  [PR #49](https://github.com/mikevocalz/Marathon-Shell/pull/49) is merged and
  green before release.
- [ ] Generate an SBOM for the exact release image and app packages, including
  Rust crates, native packages, kernel modules, Qt/WebKit and bundled assets.
- [ ] Record source commit, lockfile hashes, toolchain versions, image digest,
  package signatures and provenance attestations for each release artifact.
- [ ] Build runners use least-privilege identities, ephemeral workspaces and
  protected signing credentials. Untrusted PR code never runs with release
  signing secrets.
- [ ] Vulnerability intake has an owner, severity policy, remediation SLA and
  a published coordinated-disclosure path.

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

## 7. Known gaps that must remain visible

The current security model documents several residual gaps. They are not
implicitly accepted by this checklist:

- dconf writer authorization across apps.
- Sailjail/Keel runtime-directory and D-Bus proxy isolation.
- Pool-spare pre-adoption directory and network scope.
- Accessibility bus exposure without leaking other apps' accessible text.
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
[Code signing guide](CODE_SIGNING_GUIDE.md),
[PR #49](https://github.com/mikevocalz/Marathon-Shell/pull/49),
[PR #51](https://github.com/mikevocalz/Marathon-Shell/pull/51).