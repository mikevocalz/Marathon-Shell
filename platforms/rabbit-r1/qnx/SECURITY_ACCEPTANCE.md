# Rabbit R1 / QNX security acceptance

Do not qualify a production R1 image from a Linux host test or the desktop
Marathon sandbox. Linux uses bubblewrap, seccomp and Landlock. The native R1
uses the policy and process controls supplied with the QNX board image.

## Enforcement already in this tree

- The Linux app runner exits before starting an app if its required seccomp
  filter cannot load. Landlock remains best effort and the existing development
  bypass is unchanged; neither applies to the native R1.
- The native QuickJS worker checks its real and effective user and group IDs
  before creating a JS runtime. When started as root it clears supplementary
  groups before dropping to the existing worker UID/GID (65534), then verifies
  the resulting IDs and that no supplementary group remains. It refuses root
  user/group IDs or a failed group lookup. This is defense in depth, not an
  app sandbox. QNX requires the appropriate process abilities for transitions
  such as [clearing supplementary groups](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/s/setgroups.html).
  A missing ability causes refusal, never execution with the inherited identity.

## QuickJS worker policy

When building the QNX marathon-js target, set `-DR1_WORKER_POLICY_ID=`
to the reviewed immutable ID from the image build (0x and eight hexadecimal
digits). Never derive this setting from a running device. A fresh build
without an ID refuses configuration. The explicit development setting
`R1_ALLOW_UNCONFINED_JS_DEV=ON` is for isolated experiments only. Reject
that setting in production and use a fresh build directory.

The [preflight](tools/r1-policy-preflight.md) remains a separate diagnostic.
After the UID and group checks, marathon-js verifies the active policy and
requests the dedicated `marathon_js_t` type before creating QuickJS, including
during self-test. Failure exits with status 11. The board policy must define
that restricted type and allow the launch identity to transition to it
after dropping credentials. Review the actual type permissions and protect
the policy file and executable in the trusted image. Never grant unrestricted
type switching to make startup pass.

Run R1WorkerPolicy and R1WorkerIdentity on the host. On a test board check
the self-test with the approved policy, a mismatched build ID and a denied
transition. Confirm the resulting type and denied access independently.
This change covers the page worker only. It does not install a policy,
authorize other applications or verify boot firmware.

## Release blockers for the native image

Record the board, QNX SDP/build, image digest, source commits, loaded policy
identity, and the pass/fail/blocked outcome for each item. Do not put keys,
credentials, or private device data in the evidence.

1. **Launch and native policy.** Inventory the shell, workers, drivers and app
   entry points. Assign a distinct policy type and least-privilege identity to
   each production service. Verify on the target that missing or incorrect
   policy prevents the intended launcher from starting an untrusted app.
2. **Permission denial.** In a dedicated test app on a test image, prove that
   requests for a different app's data, a restricted service and a restricted
   device node are refused. Verify that the intended app identity can still
   access its own data and permitted services. Verify camera and gallery,
   browser, and essential shell actions without blanket privileges.
3. **Exact image.** Run the React Native QNX hardening gate on every executable
   and shared library in the unpacked release image, and retain the report and
   an image-level component inventory. A report for a staged Qt tree is not a
   report for the final image.
4. **Boot, storage and updates.** On the actual board, attest the supported boot
   chain and trust state; verify the approved signed-image and update process,
   rollback protection, recovery, key custody and protected app storage.
   Capture named evidence or an explicit blocker. Do not flash or change
   boot state merely to gather a baseline.
5. **Release sign-off.** Require an independent review and evidence of any
   scoped exception. Do not count the Linux fixture, a simulator or absent
   tooling as a native pass.

The host `R1WorkerIdentity` fixture covers credential transition order,
failures, and rejection of root IDs/groups before JavaScript. A physical R1
session with the board kit is still required, including the positive startup
case and negative authorization checks. See the
[React Native QNX production baseline](https://github.com/mikevocalz/react-native-qnx/blob/main/docs/security/QNX_PRODUCTION_BASELINE.md).

## Service startup

Set R1_SERVICE_POLICY_ID to the trusted build's immutable 0x-prefixed ID.
The shell, lease hook and clock service require marathon_shell_t,
marathon_dns_t and marathon_clock_t respectively before initialization.
A failed check exits 77. Do not ship R1_ALLOW_UNCONFINED_SERVICES_DEV.
The shell disables detached terminal startup under enforcement.

Review the board policy independently. Limit each launcher's type transition
to its assigned target. Check resolver writes only for the DNS hook and
time adjustment only for the approved clock helper. Test inherited rights
on ntpdate and any other child process. In-process QML pages share the
shell's credentials. These checks cannot isolate such pages from one another.
