# Track backend qualification in documentation and CI

Proposed for review. Hardware support remains unverified.

## Scope

Generate a support matrix from device and SoC manifests with separate rows per OS. Keep research candidates and accessories outside the list of installable images.

## Implementation sequence

Run tools/devices/devices.py check and compare generated profiles on every manifest change. Record source revision, image digest, board revision, date, test suite, skipped tests and evidence link. Show host tests, emulator boot, physical boot, peripheral checks and recovery independently.

## Acceptance tests

Fail CI on duplicate identities, stale generated rows or a physical pass with only emulator logs. Exercise missing and skipped results. Changing the image digest must leave earlier evidence visible without transferring its pass to the new build.

## Integration and regression plan

Use a repeatable Home → timer → Home interaction with normal and reduced motion. Pin base and candidate commits, image digest, build mode, panel refresh, thermal state, warmup, duration and sample count. Compare release builds using aligned monotonic timestamps. Report JS work, native processing and actual presentation separately, including median and p95 latency and missed frames.

Derive the frame interval from measured refresh. Keep host, cross-build, VM and physical results in separate columns. Mark absent presentation data unavailable. Revert a scheduling change if the targeted interaction regresses without an accepted tradeoff.

### Review sources

- [Callstack React Native performance](https://github.com/callstackincubator/agent-skills/tree/59e9d17446a248b21d86f078fcd0bd2d36db1ca4/skills/react-native-best-practices)
- [Software Mansion animation performance](https://github.com/software-mansion-labs/skills/blob/main/skills/react-native-best-practices/references/animations/animations-performance.md) (blob `5fb4ccba6035e09d3b0b7684070912777ca0f9fd`)
- [QNX platform validation](https://github.com/mikevocalz/react-native-qnx/blob/main/.agents/skills/qnx-platform-validation/SKILL.md) (blob `17f2204ef7559db79421daef61a5e110050d99b7`)
