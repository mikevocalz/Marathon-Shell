# Repository agent guidance

## Before changing code

- Read the relevant source, tests, build files and current repository documentation first.
- Check current upstream documentation and source for fast-moving APIs. Do not invent package APIs, QNX capabilities, compiler flags or device support.
- Keep changes small, reviewable and covered by regression tests.
- Do not claim a feature is complete because it compiles on a host machine. QNX/Rabbit R1 claims require a named device image and on-device evidence.

## Shuri browser

- Read `docs/design/shuri-r1-browser-architecture.md` before engine changes. It is not on `main` yet: until PR #53 merges, read it on the `docs/shuri-r1-browser-architecture` branch.
- Current `main` contains Pacific WebView (`apps/pacific/webview`), which embeds WPE WebKit in Qt Quick, and a QML browser UI (`apps/pacific/ui`). Preserve this working path while evaluating the Berry Chromium/QNX port.
- The old `feat/shuri-r1-search` branch is 1,907 commits behind `main` and 353 ahead (counted 2026-12-24); do not merge it wholesale. Reconstruct only verified Shuri work on current `main`.
- Use a backend-neutral native engine contract. Do not load two engines for one tab.
- Browser engines own DOM, JavaScript, TLS, cookies, cache, storage and page networking. Rust must not duplicate those systems.
- Target architecture, from the design document: React Native QNX / NYC Tron owns browser chrome. Qt Quick/native host owns the page surface and platform input. Keep rendering native. `main` has no React Native code yet.
- Do not add Expo native modules (the Expo Modules API) at an app/native boundary. Where a JS/native boundary is necessary, it is a Nitro V1 HybridObject in C++. Expo Router is allowed for routing, through react-native-qnx's `expo-router-qnx` port (https://github.com/mikevocalz/react-native-qnx, `packages/expo-router-qnx`).
- In React Native UI, use Zustand for application state; do not introduce React `useState`.
- Run `scripts/install-agent-skills.sh` to install the upstream Margelo and Callstack skills described in `.agents/skills/README.md`. Use `react-native-best-practices` for React Native UI performance work.

## Native and Rust code

- Follow existing C++/Rust bridge, ownership, async and workspace lint patterns.
- Prefer RAII, explicit ownership, bounded queues, typed states and cancellation.
- Verify QNX-specific process, IPC, graphics and buffer semantics against the actual target SDK.
- Add a regression test for each bug fix. Never silence warnings without a reason.

## Security and performance

- Treat page content, URLs, redirects, downloads and renderer IPC as untrusted.
- Preserve TLS verification, origin isolation, private-profile cleanup and explicit permissions.
- Measure on actual R1 hardware with device/build metadata. Keep cold and warm runs separate.
- Never trade security, standards support or correctness for a benchmark score.
- Use `.agents/skills/browser-security-review` and `.agents/skills/browser-performance-lab` for the relevant reviews.

## Writing

Use `.agents/skills/no-ai-slop` for prose review. Preserve technical precision and the author's voice; do not turn code, API names or necessary caveats into generic marketing language.
