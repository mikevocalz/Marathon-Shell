# SailTube for Rabbit R1

SailTube is a Marathon application for discovering and watching YouTube content on the Rabbit R1. It takes focused video-first behavior from Sailfish-era players as a product reference, but uses a purpose-built Marathon UI.

## Non-negotiable architecture

- **Application UI:** React Native QNX, rendered with NYC Tron UI. Qt Quick is not the application UI and must not host a competing screen tree.
- **State:** Zustand stores only. Do not introduce React useState, Redux, or a second state container.
- **Native boundary:** Nitro v1 HybridObjects, generated with Nitrogen. No Expo Modules and no handwritten JSI bridge.
- **Native playback:** use existing Marathon media/player services and the QNX multimedia backend after verifying target codec and surface capabilities. React Native owns presentation and intent; native owns decoder, audio focus, surface lifetime and playback session.
- **Engine:** Rust for bounded metadata normalization, URL parsing/validation, cache indexing, queue persistence and policy-safe provider adapters. Keep network I/O cancellable and off the UI thread.
- **Design system:** NYC Tron components and theme tokens. No parallel bespoke component library and no Qt Quick controls in the app.

The existing browser Fabric integration is the local reference for mounting NYC Tron controls in the React Native QNX host. Existing Rust workspace and Marathon media services are integration points, not reasons to duplicate platform services.

## Product principles

1. **One-thumb first.** The R1 is a small square device. Primary actions stay in the lower half and are reachable without precision swipes.
2. **Wheel is a first-class input.** Scrolling, focus movement, seeking and list navigation work with touch and the physical scroll control. Wheel events never hijack a focused text editor.
3. **No phone UI shrunk to fit.** Use square compositions, short labels, compact metadata and deliberate screen transitions.
4. **Playback wins.** Reopening SailTube returns to the active player or mini-player state, not a fresh feed.
5. **Fast first frame.** Render the shell and cached feed immediately; resolve thumbnails and metadata progressively. Never block first paint on provider calls.
6. **Honest capabilities.** Show unavailable formats, sign-in, region restrictions and playback errors clearly. Never present unsupported actions as working.

## Initial screen map

- **Home:** compact featured video, Continue Watching, and a single-column discovery feed.
- **Search:** focused search entry, recent queries and compact result rows. Submit from keyboard or R1 action button.
- **Player:** edge-to-edge video surface with low-chrome overlay, large play/pause target, wheel seeking, title/channel and a short action strip.
- **Queue:** current item plus compact next-up list; reorder and remove actions have explicit focus states.
- **Channel:** channel identity, latest videos and subscribe state.
- **Library:** history, saved playlists and liked items where provider authorization permits.
- **Settings:** playback quality preference, captions, reduced motion, data saver, cache budget and account status.

## R1 interaction model

- Touch targets are at least 44 logical units; primary player actions target 52–56 units.
- A single vertical feed is used on the 1:1 screen. No two-column card grids.
- The physical wheel scrolls the active list; while the player is focused it seeks in bounded increments. A long press enters precise seek mode.
- The side/action button toggles playback when the player is focused. A short press elsewhere activates the focused item; a long press opens contextual actions only when hardware reports a distinct long-press event.
- Back dismisses the topmost transient layer first (captions, queue, search keyboard), then returns to the previous route. It never silently stops playback.
- Focus is visible, stable and restored after overlays. Touch and hardware input share one action dispatcher.
- Respect rotation and device-profile geometry. Do not assume a phone status bar, bottom tab bar or Android navigation gesture.

## Performance budgets and instrumentation

Record real device baselines before tuning. Add marks for cold start, first interactive frame, first cached content, player surface ready, first decoded frame, wheel-to-seek response and memory after repeated video changes.

Targets to validate on Rabbit R1 hardware (not claims until measured):
- Shell first paint: p95 <= 700 ms from React surface mount.
- Cached home content: p95 <= 1.2 s after first paint.
- Local focus/wheel feedback: p95 <= 50 ms.
- No JS-thread network, image decoding, media probing or large JSON parsing.
- No full feed re-render when only playback position changes.
- Thumbnail cache is size-bounded, uses decoded-size variants and evicts by LRU.
- Feed and queue are virtualized; do not render an unbounded ScrollView of videos.
- Progress updates are coalesced to a low UI rate; decoder clock remains native.
- Release bundle excludes unused provider adapters, debug screens and sample assets.

## Legal and provider constraints

Use official YouTube APIs and supported playback mechanisms where available. Any stream-resolution adapter must be reviewed against current YouTube terms, API policies and content rights before it is enabled. Do not bypass DRM, authentication, ads, rate limits or access controls. Offline playback/downloads are not enabled unless an official provider capability and content rights permit it. Never store OAuth refresh tokens in Zustand or ordinary app storage; use the approved secure native credential store.

## References

Mobbin references are for interaction patterns, not assets or pixel copying:
- [YouTube player screen A](https://mobbin.com/screens/2003d8ce-ce98-4c05-9546-d0ed8b5e9b9d)
- [YouTube player screen B](https://mobbin.com/screens/c16adfc0-fc10-4fbd-b8dd-fc1badc385c5)
- [YouTube player screen C](https://mobbin.com/screens/643a30e8-861b-48c9-8377-e6f7a25ea412)
- [YouTube player screen D](https://mobbin.com/screens/e558b84a-dd31-4459-9b2a-78b5f1db0c78)
- [YouTube player screen E](https://mobbin.com/screens/d090eb1c-f195-483a-a894-9c8947f68423)

## Delivery slices

1. R1 shell, navigation, home/search/player UX and input/focus tests.
2. Nitro v1 playback session and hardware-input adapter over existing Marathon native media.
3. Rust provider/catalog/cache adapters with explicit policy gates and bounded concurrency.
4. Playback reliability, accessibility, offline-safe library, performance profiling and physical-device acceptance.

A draft PR is intentionally not a claim that streaming, YouTube authentication or the R1 native media path is already implemented.
