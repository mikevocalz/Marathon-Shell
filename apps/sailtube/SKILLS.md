# SailTube implementation skill references

This workstream follows the native React Native guidance already used in this repository. These are implementation references, not a claim that their commands or device tests have already run.

## Margelo React Native Skills

Pinned to `1e9e17be6f41c838db472d6a4b943fc26355a3be`:

- [api-design](https://github.com/margelo/react-native-skills/blob/1e9e17be6f41c838db472d6a4b943fc26355a3be/skills/api-design/SKILL.md): define typed public contracts and realistic call sites before implementing native behavior; use discriminated states, cancellation and explicit cleanup.
- [build-nitro-modules](https://github.com/margelo/react-native-skills/blob/1e9e17be6f41c838db472d6a4b943fc26355a3be/skills/build-nitro-modules/SKILL.md): Nitro v1 HybridObjects, one purpose/lifecycle per object, generated specs, native-state ownership, async factories and real-device validation.
- [cpp](https://github.com/margelo/react-native-skills/blob/1e9e17be6f41c838db472d6a4b943fc26355a3be/skills/cpp/SKILL.md): RAII, explicit thread ownership, no blocking UI thread, no callbacks under locks, focused implementation files and typed state.

## Callstack React Native performance

Pinned to `59e9d17446a248b21d86f078fcd0bd2d36db1ca4`:

- [react-native-best-practices](https://github.com/callstackincubator/agent-skills/blob/59e9d17446a248b21d86f078fcd0bd2d36db1ca4/skills/react-native-best-practices/SKILL.md): measure → optimize → re-measure → validate; profile actual R1 interactions; virtualize feeds; keep native work off JS; measure startup, frame time, memory and bundle size.

## Applied constraints

- Zustand is the only application state store; no React useState.
- Avoid barrel imports and unneeded runtime dependencies.
- Keep media clock, decoder and high-frequency progress native; coalesce snapshots to JS.
- Keep image decoding, provider requests, parsing and disk I/O off the JS/UI thread.
- Do not add memoization or compiler changes without profiler evidence.
- Every native session has explicit ownership, cancellation, idempotent disposal and stale-handle rejection.
- Pin dependencies and verify current upstream APIs before adding a new Nitro or QNX dependency.
- No Expo Modules, no TurboModule compatibility layer, no handwritten JSI bridge.

## Evidence status

The referenced skill documents were read for this PR. A native QNX build, Nitro code generation, R1 device profiling and end-to-end media playback are still required before claiming implementation readiness.
