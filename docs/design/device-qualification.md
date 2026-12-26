# Track backend qualification in documentation and CI

Proposed for review. Hardware support remains unverified.

## Scope

Generate a support matrix from device and SoC manifests with separate rows per OS. Keep research candidates and accessories outside the list of installable images.

## Implementation sequence

Run tools/devices/devices.py check and compare generated profiles on every manifest change. Record source revision, image digest, board revision, date, test suite, skipped tests and evidence link. Show host tests, emulator boot, physical boot, peripheral checks and recovery independently.

## Acceptance tests

Fail CI on duplicate identities, stale generated rows or a physical pass with only emulator logs. Exercise missing and skipped results. Changing the image digest must leave earlier evidence visible without transferring its pass to the new build.
