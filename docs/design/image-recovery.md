# Unify image selection, recovery and OTA validation

Proposed for review. Hardware support remains unverified.

## Scope

Select artifacts by board, revision, OS, architecture and release channel. Preserve existing Linux wrappers and distinguish QNX images from application bundles.

## Implementation sequence

Generate a signed manifest using the existing release process. Verify identity, integrity, storage layout and rollback eligibility before writes. Stage on the inactive slot where available. Require a verified recovery path for single-slot boards. Confirm the new image only after startup, storage and shell health checks.

## Acceptance tests

Reject wrong-board, wrong-OS, corrupted and stale artifacts before mutation. Simulate interruptions during staging and confirmation. On each board document a successful recovery with user data intact before enabling unattended updates.
