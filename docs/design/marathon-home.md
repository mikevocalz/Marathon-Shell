# Design Marathon Home for stationary displays

Proposed for review. Hardware support remains unverified.

## Scope

Use the smart-display form factor with independent resource limits. Start with a 960 × 480 landscape preview and an 800 × 800 circular companion preview. Keep phone navigation unchanged.

## Implementation sequence

Adapt the existing clock, Hub, media and settings surfaces. Put voice, timers and media within one tap of idle. Show listening, processing, offline and muted states. Keep controls inside the circular safe area. Hide private notifications while locked and retain local timers during network loss.

## Acceptance tests

Capture light, dark, large-text and reduced-motion previews. Test edge touches, idle dimming, wake, interruption by alarms, physical mute and reconnect. Measure memory and frame pacing on the target before enabling optional effects.
