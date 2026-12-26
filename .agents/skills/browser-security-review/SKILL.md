---
name: browser-security-review
description: Review Shuri browser changes for URL, origin, renderer, IPC, TLS, permission, private-profile, download and content security issues.
---

# Browser security review

Review browser changes as security-sensitive code. Treat every page, URL, redirect, download, renderer message, imported bookmark and external protocol request as untrusted.

## Required review areas

1. **Navigation:** allow only documented schemes; reject malformed URLs and unsafe schemes; validate redirects and external-protocol handoff.
2. **TLS:** preserve certificate and hostname verification; no release-mode bypass or silent downgrade.
3. **Origin boundaries:** associate storage, permissions, messages and downloads with the correct origin/profile.
4. **Renderer isolation:** verify process boundaries, sandbox settings, crash behavior and IPC validation for the target OS.
5. **IPC:** bound payload sizes and queues; validate version, tab, session and origin; reject stale or malformed messages.
6. **Permissions:** camera, microphone, location, notifications, clipboard and file access require explicit origin-scoped decisions.
7. **Private mode:** no persistent history, cookies, cache, local storage, session restoration or private download metadata after exit.
8. **Downloads:** normalize filenames, prevent traversal and symlink surprises, constrain destinations and handle MIME/type mismatches.
9. **Logging:** never log credentials, cookies, authorization headers, private URLs or page contents.
10. **Dependencies:** review upstream patches, third-party notices, SBOM, known vulnerabilities and license compatibility.

## Review method

- Trace input from UI/API through policy to the native engine call.
- Identify the trust boundary and the owner of each security decision.
- Check error paths, cancellation, process death and profile teardown.
- Add regression tests for every confirmed issue.
- Distinguish confirmed vulnerabilities from hardening suggestions.
- Do not claim sandboxing exists because a build flag or API name suggests it; verify runtime enforcement on QNX.

## Release blockers

Any TLS bypass, cross-origin data leak, private-profile persistence, arbitrary file write, unsafe protocol execution, unauthenticated privileged IPC or renderer compromise escaping its intended boundary blocks release.
