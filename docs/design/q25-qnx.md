# Plan a native QNX backend for Zinwa Q25

Proposed for review. Hardware support remains unverified.

## Scope

Preserve the zinwa-q25 Linux carrier, updates and keyboard profile. Reuse the mt6789 hardware description while treating Panfrost, Linux device nodes and carrier services as Linux-specific.

## Implementation sequence

Confirm board revision and boot handoff, then qualify serial, RAM, interrupts and storage in a recovery-capable test image. Bring up display, keyboard, trackpad, sound and radios independently. Advertise modem voice only after two-way audio tests.

## Acceptance tests

Compare Linux carrier output before and after adding the backend. On Q25 record cold boot, key rollover, trackpad focus, resume, incoming and outgoing calls and recovery to the previous image. Keep MP01 results separate.
