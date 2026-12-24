# SailTube implementation skill references

This workstream combines the UI/UX research practices used for this product with native React Native and performance guidance. These references are pinned where upstream commits were inspected; no skill guidance is a substitute for QNX device validation.

## UI/UX research and design

### Mobbin skills

- [best-practices](https://github.com/mobbin/mcp/blob/main/README.md): choose a specific screen or journey, inspect actual references, carry reference URLs into implementation, and do not treat Mobbin as a tool for cloning a whole product.
- [search](https://github.com/mobbin/mcp/blob/main/README.md): search one screen or flow at a time; use deep search for constrained targets; inspect screen previews rather than inferring UI from metadata.
- [redesign-screen](https://github.com/mobbin/mcp/blob/main/README.md): compare a concrete screen against real shipped patterns while retaining the product's own design system. Use screen-by-screen, not as a whole-app clone workflow.

For this app, use YouTube iOS as a behavior/transition reference:
- [Watching a video](https://mobbin.com/flows/1934ea12-3a6a-4198-9d49-b6e0e849ae12?tab=screens)
- [Comments](https://mobbin.com/flows/ec0f5980-900d-43f5-937f-5f49f88fada7?tab=screens)
- [Replies](https://mobbin.com/flows/fe769732-2a9c-4b7a-b9a9-eb2851db9a96?tab=screens)
- [Alternate watching flow](https://mobbin.com/flows/2c9532f6-476d-4a01-ada7-d908ba29736b?tab=screens)

Mobbin is used to study navigation, hierarchy and interaction patterns. Do not copy proprietary assets or pixel-perfect screens. Adapt all patterns to the R1 480 × 640 portrait canvas, wheel and action button.

## Margelo React Native Skills

Pinned to `1e9e17be6f41c838db472d6a4b943fc26355a3be`:

- [api-design](https://github.com/margelo/react-native-skills/blob/1e9e17be6f41c838db472d6a4b943fc26355a3be/skills/api-design/SKILL.md): typed public contracts, realistic call sites, discriminated states, cancellation and explicit cleanup.
- [build-nitro-modules](https://github.com/margelo/react-native-skills/blob/1e9e17be6f41c838db472d6a4b943fc26355a3be/skills/build-nitro-modules/SKILL.md): Nitro v1 HybridObjects, one purpose/lifecycle per object, generated specs, native-state ownership, async factories and device validation.
- [cpp](https://github.com/margelo/react-native-skills/blob/1e9e17be6f41c838db472d6a4b943fc26355a3be/skills/cpp/SKILL.md): RAII, explicit thread ownership, no blocking UI thread, no callbacks under locks, focused implementation files and typed state.

## Callstack React Native performance

Pinned to `59e9d17446a248b21d86f078fcd0bd2d36db1ca4`:

- [react-native-best-practices](https://github.com/callstackincubator/agent-skills/blob/59e9d17446a248b21d86f078fcd0bd2d36db1ca4/skills/react-native-best-practices/SKILL.md): measure → optimize → re-measure → validate; profile actual R1 interactions; virtualize feeds; keep native work off JS; measure startup, frame time, memory and bundle size.

## Applied constraints

- Zustand is the only application state store; no React useState.
- Keep animation progress local to transition primitives; do not publish per-frame values through Zustand.
- Use one transition coordinator and stable element IDs; avoid competing route, gesture and native-surface animations.
- Confirm QNX support for the selected animation/gesture runtime before adding it. Do not assume iOS/Android support implies QNX support.
- Avoid barrel imports and unneeded runtime dependencies.
- Keep media clock, decoder and high-frequency progress native; coalesce snapshots to JS.
- Keep image decoding, provider requests, parsing and disk I/O off the JS/UI thread.
- Do not add memoization or compiler changes without profiler evidence.
- Every native session has explicit ownership, cancellation, idempotent disposal and stale-handle rejection.
- Pin dependencies and verify current upstream APIs before adding a new Nitro or QNX dependency.
- No Expo Modules, no TurboModule compatibility layer, no handwritten JSI bridge.

## Evidence status

The referenced skill documents and Mobbin references were reviewed for this PR. Nitro code generation runs in CI with the pinned `react-native-qnx` generator. A native QNX build, R1 device profiling and end-to-end media playback are still required before claiming implementation readiness.
