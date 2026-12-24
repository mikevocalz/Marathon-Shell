# Rabbit R1 Chromium/QNX compatibility matrix

Status: not yet populated from an R1 device or licensed QNX SDK. Unknown entries are intentionally marked **Unverified**; do not treat them as supported.

| Area | Evidence to collect | Current status | Required proof |
|---|---|---|---|
| Device revision | Rabbit R1 hardware revision and board identifiers | Unverified | Device inventory attached to the build report |
| QNX runtime | Exact QNX image, SDP/runtime version and patch level | Unverified | Runtime version captured on-device |
| CPU / ABI | CPU architecture, ABI, endianness and enabled instruction sets | Unverified | Compiler target triple matches device |
| Toolchain | QNX compiler, linker, sysroot, libc and C++ standard library | Unverified | Reproducible cross-compile log |
| Chromium baseline | Pinned Chromium commit and Berry patch-series commit | Unverified | Immutable SHAs recorded in manifest |
| Build system | GN args, Ninja version, generated config and build flags | Unverified | Rebuild from clean source checkout |
| Process model | Browser/renderer process launch, permissions and crash behavior | Unverified | Renderer crash/restart test on device |
| IPC | QNX-native channel/socket/shared-memory/handle-transfer semantics | Unverified | Handle lifetime and malformed-message tests |
| Graphics | QNX Screen, EGL, GLES versions and extensions | Unverified | Enumerated extension report from target |
| Native buffers | Supported native buffer and cross-process sharing mechanism | Unverified | Zero-copy frame transport proof or measured copy fallback |
| Compositor | Qt Quick RHI backend and native surface import path | Unverified | First frame presented by Qt Quick on R1 |
| Input | Touch, scroll, keyboard, IME, pointer and accessibility routing | Unverified | Interactive test page and recorded results |
| Networking | HTTPS, redirects, certificate validation and proxy behavior | Unverified | Valid/invalid certificate fixture tests |
| Storage | Cookies, local/session storage, cache and profile separation | Unverified | Persistence and private-profile cleanup tests |
| Memory | Peak RSS, renderer count, descriptor and surface counts | Unverified | Repeated navigation/tab churn soak |
| Security | Sandbox, origin isolation, permissions and URL scheme policy | Unverified | Security test suite and threat review |
| Licensing | Chromium notices, Berry patches, third-party licenses and redistribution | Unverified | Generated SBOM and notices bundle |

## Required record for each row

- Evidence date and device identifier (do not publish serial numbers).
- Source repository, branch and immutable commit SHA where applicable.
- QNX SDK/toolchain version and relevant build flags.
- Exact command or test fixture used.
- Result, log/artifact link, owner and follow-up issue.
- Explicit distinction between host-only evidence and Rabbit R1 evidence.

## Adoption gate

Do not enable the Berry Chromium backend for R1 builds until the runtime, ABI, process, graphics, native-buffer, input, HTTPS and licensing rows have evidence. A successful host build is not a QNX runtime result. A successful QNX link is not proof of native frame presentation.
