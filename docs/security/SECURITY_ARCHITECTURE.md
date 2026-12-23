# MarathonOS Security Architecture

## Scope
This document covers MarathonOS shell, system services, applications, device integrations, and supported Linux/Android/QNX-derived targets. Each operating-system target requires its own threat model and evidence; controls do not automatically transfer between platforms.

## Security boundaries
- Bootloader, firmware, kernel, and OS services.
- Privileged MarathonOS shell and system-management services.
- Application sandbox and per-app identity.
- Native modules, device drivers, accessibility/input services, and inter-process bridges.
- Network services, update infrastructure, cloud endpoints, and removable media.

## Required controls
- Enforce least privilege and per-application permissions; deny by default.
- Keep privileged operations behind narrow, authenticated service APIs.
- Validate IPC, intents, deep links, file imports, plugin manifests, and all untrusted data.
- Protect credentials with platform keystore/keychain or hardware-backed facilities where available.
- Require TLS with correct certificate validation; disable insecure protocols and debug endpoints in production.
- Require signed updates, integrity verification, rollback protection where supported, and tested recovery.
- Apply platform sandboxing, SELinux or equivalent mandatory access controls where available, and secure system configuration.
- Harden Web/native boundaries; avoid WebViews for privileged workflows and never expose unrestricted native bridges.
- Audit device peripherals, USB/Bluetooth, input devices, cameras, microphones, and accessibility APIs with explicit permissions.
- Provide privacy-preserving audit logs; never log secrets, tokens, or sensitive payloads.
- Generate SBOMs, track CVEs, pin dependencies, verify provenance, and sign release artifacts.

## Verification
Maintain a per-device/per-OS support matrix. Test permission boundaries, sandbox escape resistance, privilege escalation, update integrity, rollback, recovery, IPC fuzzing, and offline/online threat scenarios. Record unsupported controls as explicit risks, not as assumed protections.
