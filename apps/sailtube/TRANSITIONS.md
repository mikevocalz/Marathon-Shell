# SailTube screen and element transition specification

None of the motion in this document is built. SailTube has no animation code yet, routes change without a transition, and the NYC-Tron sheet opens without one (`animationType: "none"` in its QNX build). With nothing to reduce, the reduced-motion setting changes nothing today; state and focus do not depend on motion. What is built from this document is the input and overlay behavior under "Input parity and interruption".

This document is an acceptance contract for the motion system. The goal is the continuity of the real YouTube player: a video remains the same playback session while its presentation changes between feed, full player, minimized player, comments, queue and channel surfaces. Do not treat these as unrelated pages with hard cuts.

## Navigation foundation: Expo Router

Expo Router is the canonical routing layer, not an optional convenience. Use file-based routes under a root `Slot`; the pinned React Native QNX has no native stack navigator. Route changes, params, history and Back behavior must flow through Expo Router APIs. Do not mount a second NavigationContainer or maintain a competing route registry in Zustand.

The root layout (or a persistent player layout above route content) owns the playback host/controller. The Watch route selects which media is presented; pushing comments, queue or channel routes must not destroy the underlying native playback session. Keep route params to stable IDs and restore feed/search scroll state when returning.

Expo Router changes routes without a screen transition at the pinned versions. A separate shared-element coordinator handles matched media/control geometry and element-level continuity:
- Stable shared-element IDs identify the same thumbnail, video surface, channel identity or action across route presentations.
- The shared-element coordinator interpolates bounds, crop, radius, opacity and focus using one transition progress value.
- Native playback surface readiness gates thumbnail-to-video crossfade; route animation completion does not imply media readiness.

Expo Router also documents React transition/preloading behavior as experimental in SDK 58+. Treat that as an optional route-rendering optimization, not as the shared-element animation engine. Enable only after the exact pinned SDK and QNX runtime are verified.

### Shared-element support gate

React Navigation documents Reanimated shared-element transitions via `sharedTransitionTag`, but marks the feature experimental. Reanimated 4 requires Fabric and a feature flag; that documentation does not establish QNX support. Therefore:
1. Verify the exact Reanimated, Expo Router, React Native QNX and Fabric versions/configuration in this repository.
2. Build and run a QNX proof of concept on target hardware before enabling the native shared-transition path.
3. If QNX support is missing, use the app's shared-element coordinator with a QNX-supported animation driver while retaining Expo Router for all routes.
4. Do not add an unsupported dependency, Expo Module, handwritten JSI bridge, or parallel router to obtain the effect.

## Reference flow

Use the YouTube iOS watching-video and comments flows as behavioral references. Translate the interaction patterns to the R1 rather than copying phone geometry:
- [YouTube — Watching a video flow](https://mobbin.com/flows/1934ea12-3a6a-4198-9d49-b6e0e849ae12?tab=screens)
- [YouTube — Comments flow](https://mobbin.com/flows/ec0f5980-900d-43f5-937f-5f49f88fada7?tab=screens)
- [YouTube — Replies flow](https://mobbin.com/flows/fe769732-2a9c-4b7a-b9a9-eb2851db9a96?tab=screens)
- [YouTube — alternate Watching a video flow](https://mobbin.com/flows/2c9532f6-476d-4a01-ada7-d908ba29736b?tab=screens)

Mobbin search is evidence gathering: inspect actual screen previews and flow ordering before implementation. Keep the app's own Tron tokens, R1 geometry and interaction model.

## Core screen transitions

### Feed → full player
- The selected feed thumbnail is the source element for the transition.
- Expand its bounds into the player video viewport with a matched-geometry transition where the RN QNX renderer supports it; otherwise use a coordinated size/position interpolation plus a short image-to-video crossfade.
- The video surface must attach without a black flash. Keep the thumbnail visible beneath the surface until the first decoded frame is ready, then crossfade.
- Title and channel metadata move into their player positions; avoid duplicate copies appearing simultaneously.
- The rest of the feed recedes/fades only after the selected item has begun its expansion.
- Playback starts according to the user's explicit activation and provider rules; transition animation must never delay playback preparation.

### Full player → minimized player
- Collapse the same video surface into a compact mini-player anchored to a stable R1 edge/rail region.
- Preserve the exact playback session and clock. Never stop and recreate the stream just to minimize.
- Title truncates smoothly; controls reduce to play/pause and dismiss/close where appropriate.
- The underlying screen becomes interactive after the mini-player settles.
- Reopening the mini-player expands the same surface back to full player using the reverse path.
- If the native surface cannot be resized in-place, keep the native session alive and perform a coordinated surface handoff with an explicit ready signal; no audible restart or lost position.

### Player → comments / description / queue
- Present comments, description and queue as layered sheets or focused panels above the still-visible player context, not as a hard route replacement.
- On the 480 × 640 R1 display, sheets use a deliberate compact height with a visible grab/focus handle and a clear close/back affordance. Avoid tall phone-style bottom sheets that obscure all player context.
- The player remains mounted and playback continues unless the user explicitly pauses.
- Opening comments animates the comments panel from the action origin; the comment list enters with a subtle stagger only on first presentation.
- Replies push within the comments layer; Back returns to the parent comment context, not the video feed.
- Queue item selection morphs the queue selection into the player title/thumbnail and changes media only after the selected item is committed.
- Closing the sheet restores focus to the exact invoking control.

### Player → channel / video details
- Channel avatar/name and selected recommendation thumbnail are transition origins.
- Move the selected identity/media element to its destination while surrounding content fades or shifts by a small distance.
- Back returns to the player at the same playback position, with controls/focus restored.
- A recommendation tap creates a new playback item in the existing player session controller; do not create stacked, orphaned player sessions.

### Search and library
- Search entry expands from the search affordance into a focused input state; recent queries crossfade into results.
- Query changes update result content in place. Cancel stale requests before the next result set animates in.
- Search result → player uses the same thumbnail-to-player transition as the home feed.
- History/library list selection highlights first, then transitions the selected media identity into the player.
- Preserve search query and scroll position when returning from playback.

## Element-level motion

Use a small set of reusable transition primitives rather than bespoke animations per screen:

1. **Shared media element:** thumbnail/video frame geometry, corner radius and crop interpolate together.
2. **Metadata continuity:** title/channel labels translate and crossfade between source and destination; never animate two competing titles.
3. **Action morph:** play/pause, expand/minimize and queue actions morph icon/state in place while preserving a stable hit target.
4. **Sheet choreography:** sheet position and scrim opacity are coordinated; sheet content enters after the container begins moving.
5. **List continuity:** selected row keeps its identity; non-selected rows fade/translate modestly and restore without reloading.
6. **Focus continuity:** focus ring moves with the selected element and lands on the corresponding control after completion.
7. **Progress continuity:** seek rail and buffered progress retain values across overlay and route changes; no reset or flash.

Avoid decorative parallax, excessive spring bounce, large stagger chains and continuous motion. Animation must communicate hierarchy, continuity and action.

## Motion tokens and timing

Centralize timings and easing in the Tron theme/motion layer; do not scatter raw durations through components. Initial tuning values, to be measured on R1 hardware:

| Motion | Target duration |
|---|---:|
| Press/focus feedback | 90–130 ms |
| Small element state change | 120–170 ms |
| Sheet/panel enter or exit | 180–240 ms |
| Feed thumbnail → player | 220–300 ms |
| Player expand/minimize | 220–300 ms |
| Route content crossfade | 140–190 ms |

Use a restrained ease-out for entry and ease-in for exit. Shared-element geometry and opacity should use the same progress value so they do not drift apart. Springs are reserved for direct manipulation and must settle quickly without overshoot that clips on the small screen.

These are starting tokens, not measured device performance claims. Confirm the actual animation driver and supported properties on the React Native QNX target before selecting a library. Reanimated or Gesture Handler may only be used after verifying QNX support in the pinned project version. Do not add Expo Modules, an unsupported native dependency, or a second animation runtime to force an effect.

## Input parity and interruption

- Touch, wheel, hardware action and Back invoke the same semantic navigation/action dispatcher.
- Hardware Back first dismisses the active overlay, then calls Expo Router's back action. It must not stop playback as a side effect.
- Wheel input scrolls/focuses the active layer; it must not trigger accidental seek while a modal/sheet owns focus.
- During an in-flight transition, a new action either reverses the same transition cleanly or queues one deterministic next action. Never allow overlapping animations to leave mismatched layout/focus state.
- Gesture-driven drag may follow the finger, but release snaps to a defined open/closed state. Cancellation returns to the exact starting state.
- Route changes, media changes and native surface readiness are separate state machines. A route animation must not imply that playback is ready.
- On app background/foreground, restore the correct presentation without replaying the entire entrance sequence.

## Accessibility and reduced motion

- Reduced motion replaces geometry morphs with short opacity transitions and immediate state changes; no information is available only through animation.
- Focus and selected states remain visible without animation.
- Respect contrast, hit target sizes and screen-reader announcements.
- Never use animation as the only indication that buffering, seeking, playback or queue selection succeeded.

## Implementation architecture

- Expo Router is the single source of truth for route identity and navigation history.
- A Zustand presentation slice owns overlay stack, transition intent, selected element IDs and focus restoration target; do not duplicate route state in Zustand and do not use React useState.
- Player/session state stays in the player slice; native decoder clock remains native and publishes coalesced snapshots.
- A single transition coordinator maps semantic actions to Expo Router navigation plus named element transitions and owns cancellation/reversal.
- Shared-element registry uses stable media/control IDs, not array indices or unstable list keys.
- Animation values remain local to transition primitives; do not broadcast per-frame animation progress through Zustand.
- Native surface readiness and first-frame events gate the thumbnail-to-video crossfade.
- Every transition has enter, exit, reverse, interrupted and reduced-motion test cases.

## Acceptance tests

- Feed thumbnail expands into the player with no black frame, title duplication or audible restart.
- Minimize and restore preserve playback position and native session identity.
- Comments, replies and queue open/close without unmounting the player.
- Back closes overlays in stack order and returns focus to the originating control.
- Rapid double taps, repeated Back presses and interrupted drags do not strand the app between layouts.
- A new video selection cancels stale metadata/thumbnail transitions and does not resurrect the previous item.
- Reduced motion retains all state and focus cues.
- Profile actual R1 hardware for transition frame pacing, JS thread stalls, dropped frames and memory while opening/closing the player repeatedly.
