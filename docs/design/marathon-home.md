# Design Marathon Home for stationary displays

Proposed for review. Hardware support remains unverified.

## Scope

Use the smart-display form factor with independent resource limits. Start with a 960 × 480 landscape preview and an 800 × 800 circular companion preview. Keep phone navigation unchanged.

## Implementation sequence

Adapt the existing clock, Hub, media and settings surfaces. Put voice, timers and media within one tap of idle. Show listening, processing, offline and muted states. Keep controls inside the circular safe area. Hide private notifications while locked and retain local timers during network loss.

## Acceptance tests

Capture light, dark, large-text and reduced-motion previews. Test edge touches, idle dimming, wake, interruption by alarms, physical mute and reconnect. Measure memory and frame pacing on the target before enabling optional effects.

## Integration and regression plan

For a React Native client, give Home, timer detail and settings distinct routes under one Expo Router layout. Pass a timer ID and resolve it from the host. Back returns focus to the originating tile. If the timer expired, show its unavailable state and a way home. Verify these routes in the QNX router port before depending on native transitions.

Animate the listening indicator with opacity or scale only while visible. With reduced motion, replace the pulse with a steady icon and text. Interrupt the transition with mute and verify that the muted state appears immediately. Profile the release build from tap to first visible update, separating JS work from Qt rendering and panel presentation.

### Review sources

- [Expo Router](https://github.com/expo/skills/blob/main/plugins/expo/skills/expo-router/SKILL.md) (blob `37e6df8e7d046b2cd0ef0c29addf1ffe3e762704`)
- [Software Mansion animation performance](https://github.com/software-mansion-labs/skills/blob/main/skills/react-native-best-practices/references/animations/animations-performance.md) (blob `5fb4ccba6035e09d3b0b7684070912777ca0f9fd`)
- [Callstack React Native performance](https://github.com/callstackincubator/agent-skills/tree/59e9d17446a248b21d86f078fcd0bd2d36db1ca4/skills/react-native-best-practices)
- [QNX platform validation](https://github.com/mikevocalz/react-native-qnx/blob/main/.agents/skills/qnx-platform-validation/SKILL.md) (blob `17f2204ef7559db79421daef61a5e110050d99b7`)
