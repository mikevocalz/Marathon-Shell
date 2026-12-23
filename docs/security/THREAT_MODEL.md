# Marathon Threat Model

## Assets
Boot and update integrity; signing keys; user credentials and personal data; system integrity; application data; device peripherals; network identity; availability; safety-relevant functions where present.

## Adversaries
Malicious applications or plugins; compromised dependencies/build systems; remote network attackers; malicious or compromised peripherals; local unprivileged users/processes; supply-chain attackers; accidental operator error.

## Attack surfaces
Boot and recovery; update packages; IPC and native bridges; resource managers and drivers; parsers and file import/export; networking and discovery; Bluetooth/USB/input devices; app permissions and sandboxing; debug interfaces; build and release pipeline.

## Threat scenarios and controls
- Privilege escalation: least privilege, process isolation, policy tests, negative authorization tests.
- Memory corruption: memory-safe implementation, compiler hardening, static analysis, sanitizers, fuzzing.
- Malicious IPC input: authenticated peers, strict schemas, bounds checks, rate limits, fuzz tests.
- Supply-chain compromise: SBOM, pinned dependencies, provenance, secret scanning, signed artifacts.
- Malicious update or downgrade: signed metadata/packages, version monotonicity, rollback protection, recovery tests.
- Credential theft: hardware-backed secret storage, short-lived credentials, redaction, rotation.
- Denial of service: quotas, timeouts, watchdogs, resource partitioning, graceful recovery.
- Debug exposure: production configuration audit and automated checks.

## Risk process
Score likelihood and impact; identify affected targets and versions; assign an owner and due date; define compensating controls; add regression tests; verify remediation independently. Revisit after architecture changes, new device support, major dependencies, and security incidents.
