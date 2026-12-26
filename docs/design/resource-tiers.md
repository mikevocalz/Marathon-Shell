# Extend DeviceProfile for 1 GB hosts and adaptive layouts

Proposed for review. Hardware support remains unverified.

## Scope

Keep resource tier independent of form factor. A 1 GB Cronos candidate would combine ultra-light and smart-display. Preserve existing defaults for all unannotated manifests. Accessories have separate capabilities and cannot lower host limits.

## Implementation sequence

Resolve display shape, DPI, orientation, input, power and connectivity separately. Reserve system memory first, then cap app processes, workers and decoded caches within the measured remainder. Suspend idle work before trimming foreground assets. Start optional services on demand. Require measured headroom for local AI and verified GPU features for effects. Preserve text scale, reduced motion and security policy.

## Acceptance tests

Exercise identical layouts under two budgets and one budget across round and rectangular layouts. On a 1 GB host measure peak memory, audio underruns and frame times during repeated app switches. Require recovery after pressure without losing active input or killing the shell.

## Proposed application API

This public contract passed a Node TypeScript syntax check. Type checking, Nitrogen generation and QNX execution remain pending.

```ts
type ProfileSnapshot = Readonly<{
  memoryBudgetBytes: number
  displayShape: "round" | "rectangular" | "unknown"
  supportsGpuEffects: boolean
}>
interface HostProfile {
  readonly current: ProfileSnapshot
  addChangeListener(listener: (next: ProfileSnapshot) => void): { remove(): void }
}
function observeProfile(profile: HostProfile, render: (p: ProfileSnapshot) => void) {
  const subscription = profile.addChangeListener(render)
  try {
    render(profile.current)
  } catch (error) {
    subscription.remove()
    throw error
  }
  return () => subscription.remove()
}
```

Expose the last complete host snapshot synchronously. Build it off the UI thread before publishing the service. Never probe hardware from the getter. An unknown shape remains explicit. A missing memory measurement must not silently mean unlimited memory.

Publish immutable snapshots on one owner queue. Deliver changes in order, skip removed listeners and preserve the last valid snapshot on refresh failure. Surface the failure through the host diagnostic service. Test unsubscribe during delivery, host teardown and pairing a round display without changing host dimensions.

## Native review decisions

[Margelo revision d774c5108c38ecf33dd9ecef5c55ee699ce268d0](https://github.com/margelo/react-native-skills/tree/d774c5108c38ecf33dd9ecef5c55ee699ce268d0/skills)

| Guidance | Decision |
| --- | --- |
| api-design | Separate cached reads from change subscriptions. |
| build-nitro-modules | Verify the generated Nitro v1 C++ signatures before implementing the adapter. Keep wire types private. |
| cpp | Publish immutable values from one owner queue. |

## Integration and regression plan

Replay the same idle, scrolling and voice-interruption trace on both resource tiers. Count React commits while the host publishes unchanged snapshots. Expect no additional renders for unchanged selected values. Keep per-frame animation state out of the profile store. Stop hidden animations and preserve a static status indicator in reduced motion.

Compare release builds on the same image and refresh rate. Record peak resident memory, missed presentations and audio interruptions. Report unavailable display timing explicitly when running offscreen.

### Review sources

- [Callstack React Native performance](https://github.com/callstackincubator/agent-skills/tree/59e9d17446a248b21d86f078fcd0bd2d36db1ca4/skills/react-native-best-practices)
- [Software Mansion animation performance](https://github.com/software-mansion-labs/skills/blob/main/skills/react-native-best-practices/references/animations/animations-performance.md) (blob `5fb4ccba6035e09d3b0b7684070912777ca0f9fd`)
- [QNX platform validation](https://github.com/mikevocalz/react-native-qnx/blob/main/.agents/skills/qnx-platform-validation/SKILL.md) (blob `17f2204ef7559db79421daef61a5e110050d99b7`)
