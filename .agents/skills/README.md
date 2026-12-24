# Engineering agent skills

These skills are selected for Marathon's native browser and QNX work. Keep skill guidance separate from runtime dependencies: installing a skill does not add a package to the application.

## Installing the upstream skills

```sh
scripts/install-agent-skills.sh
```

The script needs Node.js and network access. It runs the Skills CLI (`skills@1.12.2`, through `npx`) once per upstream repository, pinned to the commit named in each section below, and writes only to `.agents/skills/` in this checkout. Those directories are listed in `.gitignore`: upstream skills are installed, not committed. The script does not prompt, and it exits non-zero if the CLI fails or if a named skill does not exist at the pinned commit.

To move a pin, review the upstream diff, change the commit in the script and in this file, and run the script again.

## Upstream Margelo React Native skills

Use these skills selectively:

- `build-nitro-modules`: Nitro V1, Nitrogen, HybridObjects, native views and C++/Swift/Kotlin binding design.
- `cpp`: C++ ownership, RAII, CMake, async boundaries and platform bridges. This is the primary Margelo skill for the QNX browser host.
- `api-design`: public TypeScript API shape and stable cross-platform contracts.
- `kotlin` and `swift`: use only for platform-specific code in the Android/iOS targets; they are not substitutes for QNX APIs.

Upstream: https://github.com/margelo/react-native-skills

Pinned commit: `d774c5108c38ecf33dd9ecef5c55ee699ce268d0` (`main` on 2026-12-24).

License status at that commit: the repository has no LICENSE file and GitHub reports no license for it. Of the five skills installed here, only `build-nitro-modules` declares `license: MIT` in its `SKILL.md` frontmatter; `cpp`, `api-design`, `kotlin` and `swift` declare none. Install these skills from upstream; do not copy them into this repository. Check the license again before vendoring any of them.

## Upstream Callstack React Native skill

- `react-native-best-practices`: React Native performance guidance, covering FPS, time to interactive, bundle size, memory, re-renders and animations. Use it for React Native UI in this repository. Its profiling steps assume iOS and Android tooling; on QNX, measure on the device (see `browser-performance-lab`) instead of trusting a number from another platform.

Upstream: https://github.com/callstackincubator/agent-skills

Pinned commit: `59e9d17446a248b21d86f078fcd0bd2d36db1ca4` (`main` on 2026-12-24).

License status at that commit: MIT. The repository has a root `LICENSE`, and the skill's `SKILL.md` frontmatter declares `license: MIT`. It is installed, not vendored, like the Margelo skills; the installed copy is 6.4 MB, most of it reference images.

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
- Do not add Expo native modules (the Expo Modules API) at an app/native boundary. Use the existing native QNX host, and a Nitro V1 HybridObject only where a JS/native boundary is required. Expo Router is allowed for routing, through react-native-qnx's `expo-router-qnx` port.
- Prefer C++/Rust native implementations for QNX. Kotlin and Swift skills apply only to their respective platforms.
- In React Native UI code, use the project's Zustand state model; do not introduce React `useState` for application state.
- Read the current source, build configuration and tests before editing. Do not invent APIs, toolchain versions or device capabilities.
- Do not claim a QNX/R1 feature works until it has passed a device test on a named image and hardware revision.
