# Evaluate Echo Show 5 Cronos on MT8163

Proposed for review. Hardware support remains unverified.

## Scope

Scope the investigation to Echo Show 5 second generation (2021). Treat MT8163 as the candidate until the matched board tree confirms it. A LineageOS boot alone cannot establish QNX compatibility.

## Implementation sequence

Review [LineageOS](https://xdaforums.com/t/4772598/) and [recovery notes](https://xdaforums.com/t/4772596/) against the exact firmware. Inventory source revisions, licenses, firmware dependencies, CPU entry mode and reserved memory. Verify recovery before hardware trials. Prioritize serial, timers, storage, panel and touch, then network, audio, microphone mute and camera privacy.

## Acceptance tests

Require a recorded AArch64 handoff, QNX startup log, stable touch coordinates and sustained audio within the measured memory budget. Keep acceleration disabled until a compatible driver passes on-device tests. Do not infer support for other Echo generations.
