# Engineering agent skills

These skills are selected for Marathon's native browser and QNX work. Keep skill guidance separate from runtime dependencies: installing a skill does not add a package to the application.

## Upstream Margelo React Native skills

Install the upstream skills into this repository with the Skills CLI:

```sh
npx skills add margelo/react-native-skills --skill build-nitro-modules --skill cpp --skill api-design --skill kotlin --skill swift
```

Use these skills selectively:

- `build-nitro-modules`: Nitro V1, Nitrogen, HybridObjects, native views and C++/Swift/Kotlin binding design.
- `cpp`: C++ ownership, RAII, CMake, async boundaries and platform bridges. This is the primary Margelo skill for the QNX browser host.
- `api-design`: public TypeScript API shape and stable cross-platform contracts.
- `kotlin` and `swift`: use only for platform-specific code in the Android/iOS targets; they are not substitutes for QNX APIs.

Upstream: https://github.com/margelo/react-native-skills

Reviewed source revision: `main` at review time. The upstream repository does not currently expose a root LICENSE file in the inspected tree; install from upstream rather than copying unlicensed skill files into this repository. Re-check upstream license terms before vendoring any additional skill content.

## No AI Slop

The MIT-licensed No AI Slop skill is vendored under `.agents/skills/no-ai-slop/`, with its upstream evaluation checklist and license notice. It applies to prose, release notes, PR descriptions and documentation. It must not alter code semantics or remove necessary technical detail.

Upstream: https://github.com/petergyang/no-ai-slop

## Marathon-specific skills

The following local skills are maintained with this repository:

- `qnx-browser-engine`: native browser-engine porting, QNX graphics and process/IPC validation.
- `marathon-rust-services`: Rust workspace boundaries, FFI ownership, async and testing.
- `browser-security-review`: origin policy, renderer isolation, permissions, downloads and private profiles.
- `browser-performance-lab`: reproducible R1 startup, navigation, rendering and memory measurements.

## Project guardrails

- Do not replace Chromium or WPE with HTML extraction or a remote screenshot service.
- Do not duplicate browser-engine networking, TLS, cookies or cache in Rust.
- Do not introduce Expo Modules. Use the existing native QNX host and Nitro V1 only where a JS/native boundary is required.
- Prefer C++/Rust native implementations for QNX. Kotlin and Swift skills apply only to their respective platforms.
- In React Native UI code, use the project's Zustand state model; do not introduce React `useState` for application state.
- Read the current source, build configuration and tests before editing. Do not invent APIs, toolchain versions or device capabilities.
- Do not claim a QNX/R1 feature works until it has passed a device test on a named image and hardware revision.
