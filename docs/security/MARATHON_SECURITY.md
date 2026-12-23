# Marathon Security Policy

## Release principle
Security is a release requirement. Marathon must not knowingly ship unresolved critical or high-severity vulnerabilities. Every finding must be triaged, assigned, tracked to remediation, and verified by a regression test where practical. Exceptions require a documented owner, rationale, compensating controls, and expiry date; exceptions never convert a failed gate into a clean result.

## Secure engineering requirements
- Least privilege by default; no unnecessary administrator, root, or privileged process execution.
- Explicit trust boundaries between kernel, drivers, system services, IPC endpoints, applications, and network interfaces.
- Validate all external input, lengths, encodings, paths, handles, messages, and serialized data at trust boundaries.
- Prefer memory-safe languages for new components where platform constraints permit. For C/C++, use bounds-safe APIs, compiler hardening, static analysis, sanitizers in test builds, and fuzzing.
- Authenticate and authorize IPC and service operations; do not rely on obscurity or caller-provided identity.
- Encrypt sensitive data in transit and at rest; protect secrets in hardware-backed storage where available.
- Require authenticated, signed updates, anti-rollback controls where supported, and a tested recovery path.
- Keep production debug interfaces disabled or strongly authenticated and access-controlled.
- Maintain an SBOM for every release and monitor direct and transitive dependencies for known vulnerabilities.
- Sign release artifacts and protect signing keys outside source control.

## Vulnerability severity and release gates
- Critical: block release; immediate incident response.
- High: block release until fixed and verified, or a formally approved, time-limited exception with documented compensating controls.
- Medium/Low: documented risk, owner, and remediation target.
- A passing scanner is not proof of absence of vulnerabilities. Findings must be reviewed and security testing must include manual threat analysis.

## Required verification
PRs must pass available static analysis, secret scanning, dependency review, and applicable tests. Release candidates require SBOM generation, artifact signature verification, dependency/CVE review, threat-model review, and security regression results.

## Reporting
Report suspected vulnerabilities privately using the repository's GitHub Security Advisories / private vulnerability reporting when enabled. Do not publish exploit details in public issues. Include affected versions, impact, reproduction information, and suggested mitigations. Coordinate disclosure and patch release with maintainers.

## Governance
Security owners review critical/high findings, exceptions, threat-model changes, third-party dependencies, and release readiness. Review this policy at least quarterly and after material architecture changes.
