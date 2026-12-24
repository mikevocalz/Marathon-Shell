# SailTube for Rabbit R1

SailTube is a Marathon application for discovering and watching YouTube content on the Rabbit R1. It takes focused video-first behavior from Sailfish-era players as a product reference, but uses a purpose-built Marathon UI.

## What exists today

The app shell is built and checked in CI. Playback, the catalog and Google sign-in are not: their native halves do not exist yet, and every screen that needs one says so on screen.

Built, under `apps/sailtube/`:

- **Routes** (`app/`): the ten Expo Router routes in the tree below, in TypeScript, rendered with NYC-Tron components only.
- **Input** (`src/input/`): one dispatcher for the wheel, the side button, Back and touch, with an overlay stack. `src/input/dispatcher.ts` holds the rules as plain functions.
- **State** (`src/stores/`): Zustand stores only. `check.cjs` fails on `useState` or `useReducer` anywhere in `app/`, `src/` or `native/specs/`.
- **Native boundary** (`native/specs/*.nitro.ts`): Nitro v1 specs for `SailTubePlaybackSession`, `SailTubeInput`, `SailTubeSecureStore` and `SailTubeGoogleAuth`, with the generated C++ registration in `native/generated/`. `src/native/` creates each object or reports why it cannot. No C++ implementation of these classes exists.
- **Catalog boundary** (`src/catalog/catalog.ts`): the `CatalogProvider` interface. No provider is installed, so Home, Search and Channel show "No video catalog yet".
- **Checks**: `check.cjs` and `bundle.cjs`, run by `.github/workflows/sailtube-qnx-integration.yml` against `mikevocalz/react-native-qnx` at `4b62fbd5bca323af510760184fcfa87c2d443226` and `mikevocalz/NYC-Tron-UI` at `08874605544ab0089c801ad856806cffacb4ecba`.

```sh
node check.cjs  <react-native-qnx> <nyc-tron-ui> <output dir>
node bundle.cjs <react-native-qnx> <nyc-tron-ui> <output dir>
```

Both need the framework checkout installed (`pnpm@12.26.0 install --frozen-lockfile`) and the NYC-Tron checkout installed and built (`pnpm@12.18.0`). `check.cjs` runs the state-hook ban, the Nitro binding currency check, `tsc`, the dispatcher and request tests, and two mounted tests that render every route through the real `ExpoRoot` in Node: once with no native objects, once with test doubles from `tests/doubles.cjs`. `bundle.cjs` builds the Metro bundle for the `marathon` platform and compiles it to Hermes bytecode (`SailTube.hbc`, 2,346,181 bytes when the 2.5 MiB ceiling was set).

Not established by anything in this directory:

- QNX compilation of the native objects. The generated bindings include `SailTube*.hpp` headers that have not been written.
- The Qt plugin mount, and registration of SailTube in the R1 image.
- Any behavior on a Rabbit R1 or any other device. The mounted tests run in Node against a stand-in for React Native.
- Google OAuth. No client ID is configured and no request has been made to Google.
- Playback. No video surface view and no playback backend exist.

### Where the pinned toolchain differs from the first draft of these specs

- **No native stack.** `packages/expo-router-qnx` at the pin substitutes `react-native-screens` with a shim and its README says no stack navigator is provided. The root layout is therefore a `Slot`. Expo Router still owns history, params and Back through its JavaScript stack router, but there are no screen-level enter or exit animations, and a route's component unmounts when another is pushed. List position survives because the focused row lives in the input store.
- **Nitrogen has no QNX or Marathon target.** The bindings come from the pinned repository's own `scripts/nitro-platform-codegen.mjs` (`tools/nitro-codegen.mjs` calls its `parseHybridSpec` and `renderGeneralBinding`). That generator accepts one class per file with `number`, `boolean`, `string`, `string[]`, flat structs, `Promise` returns and callback parameters. It has no unions, no optional fields and no HybridObject return types, so string states cross as plain strings that `src/native/` validates, listeners return a numeric id for `removeListener(id)`, and there is no `SailTubePlayback` factory: `new SailTubePlaybackSession()` opens the session.
- **The Expo Router adapter acts only for the `qnx` platform.** `bundle.cjs` builds for `marathon` and asks the adapter's resolver as `qnx`, so the same shims apply. Nothing is copied from the adapter.
- **NYC-Tron styles with class names and Marathon has no Uniwind compiler.** `src/tron/native-peer.tsx` is what the built NYC-Tron components get as `react-native`; it resolves their class names against the active Tron theme. The mounted test fails on any class name it cannot resolve.

## Non-negotiable architecture

- **Application UI:** React Native QNX, rendered with NYC Tron UI. Qt Quick is not the application UI and must not host a competing screen tree.
- **Routing and navigation:** Expo Router is the canonical route system. Use file-based routes, nested layouts and Expo Router's `Slot` and `router` APIs for screen lifecycle, Back behavior and route params. Do not introduce a parallel React Navigation container or custom route registry.
- **State:** Zustand stores only. Do not introduce React useState, Redux, or a second state container.
- **Native boundary:** Nitro v1 HybridObjects, generated with the pinned `react-native-qnx` platform codegen. No Expo Modules and no handwritten JSI bridge.
- **Native playback:** use existing Marathon media/player services and the QNX multimedia backend after verifying target codec and surface capabilities. React Native owns presentation and intent; native owns decoder, audio focus, surface lifetime and playback session.
- **Engine:** Rust for bounded metadata normalization, URL parsing/validation, cache indexing, queue persistence and policy-safe provider adapters. Keep network I/O cancellable and off the UI thread.
- **Design system:** NYC Tron components and theme tokens. No parallel bespoke component library and no Qt Quick controls in the app.

The existing browser Fabric integration is the local reference for mounting NYC Tron controls in the React Native QNX host. Existing Rust workspace and Marathon media services are integration points, not reasons to duplicate platform services.

## Expo Router architecture

Expo Router owns all user-visible navigation. The route tree is:

```text
apps/sailtube/
  app/
    _layout.tsx             # root Slot, theme provider, input and account start-up
    index.tsx               # home/feed
    search.tsx
    library/
      index.tsx
      history.tsx
    channel/[channelId].tsx
    watch/[videoId].tsx     # player presentation route
    settings.tsx
    settings/account.tsx    # Google / YouTube account status
    auth/youtube.tsx        # device-code pairing flow
```

These files exist. `index.js` registers the `SailTube` component, which renders `ExpoRoot` inside the pinned adapter's `QnxRouterProvider`.

- Use Expo Router's root `Slot`; use `router.push`, `router.back` and route params rather than hand-maintained navigation state.
- The playback session lives in `src/player/controller.ts`, above every route. The `/watch/[videoId]` route asks it for a media id; opening the same id again does not load it again, and leaving the route does not stop it.
- Google device authorization lives in `src/auth/controller.ts` and the native object it owns, so route changes do not restart it. The pairing route reads only the verification URL, the user code and the expiry from the store.
- Use a single navigation/transition coordinator to connect Expo Router route actions with shared-element geometry, focus restoration and native surface readiness. Zustand stores semantic navigation/presentation state only; Expo Router remains the source of route truth.
- Route params contain stable media/channel IDs, never access tokens, device codes, signed URLs or large media objects.
- Hardware Back delegates to Expo Router after the active overlay has had first refusal. Preserve player session and feed/search scroll context when navigating back.

### Shared-element strategy and QNX gate

Nothing in this section is built. SailTube has no animation code of its own yet.

The desired YouTube-style thumbnail-to-player and player-to-mini-player motion is a first-class requirement, but it must not be tied to an unverified platform feature.

1. First implement a reusable shared-element layer with stable media IDs and coordinated source/destination geometry (bounds, crop, radius, opacity), driven by one transition progress value.
2. Use native-stack/Reanimated shared transitions (`sharedTransitionTag`) only if the pinned Reanimated version, Fabric configuration, React Native QNX renderer and QNX native-stack implementation all support it in a real build. React Navigation documents this capability as experimental; do not assume it is production-ready or available on QNX.
3. If that gate fails, keep Expo Router for routing and implement the element morph in a QNX-supported animation driver within the persistent RN surface. Do not fall back to a second router or an Expo Module.
4. Expo Router's screen transitions and React transition/preloading features are separate from shared-element geometry. Enable experimental navigation transition modes only after verifying the pinned Expo Router SDK and QNX behavior.

## Product principles

1. **One-thumb first.** The R1 is a small portrait device with a 480 × 640 px panel (see UX_SPEC.md, "Canvas and layout"). Primary actions stay in the lower half and are reachable without precision swipes.
2. **Wheel is a first-class input.** Scrolling, focus movement, seeking and list navigation work with touch and the physical scroll control. Wheel events never hijack a focused text editor.
3. **No phone UI shrunk to fit.** Use single-column portrait compositions, short labels, compact metadata and deliberate screen transitions.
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
- **Settings / Account:** playback preferences, cache budget, Google account connection and disconnect.
- **YouTube pairing:** a one-time code and verification URL entered on a phone/computer; no password entry or embedded Google login webview on the R1.

## R1 interaction model

- Touch targets are at least 44 logical units; primary player actions target 52–56 units.
- A single vertical feed is used on the 480 px wide portrait screen. No two-column card grids.
- The physical wheel scrolls the active list; while the player is focused it seeks in bounded increments. A long press enters precise seek mode.
- The side/action button toggles playback when the player is focused. A short press elsewhere activates the focused item; a long press opens contextual actions only when hardware reports a distinct long-press event.
- Back dismisses the topmost transient layer first (captions, queue, search keyboard, auth pairing), then returns to the previous route. It never silently stops playback.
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

## YouTube account authorization

See [AUTH_SPEC.md](./AUTH_SPEC.md) for the full Google OAuth device authorization design, scopes, native token lifecycle, disconnect behavior and acceptance tests.

- Use Google's **TVs and Limited Input Devices** OAuth client type and device-code pairing flow.
- Initial scopes are `openid`, `profile`, `email` and `https://www.googleapis.com/auth/youtube.readonly`.
- Public search/metadata remains available when signed out; private account data requires consent.
- The device flow does not support `youtube.force-ssl`; do not expose features that require it.
- Account authorization does not supply raw video stream URLs or replace a compliant YouTube playback path.

## References

Mobbin references are for interaction patterns, not assets or pixel copying:
- [YouTube player screen A](https://mobbin.com/screens/2003d8ce-ce98-4c05-9546-d0ed8b5e9b9d)
- [YouTube player screen B](https://mobbin.com/screens/c16adfc0-fc10-4fbd-b8dd-fc1badc385c5)
- [YouTube player screen C](https://mobbin.com/screens/643a30e8-861b-48c9-8377-e6f7a25ea412)
- [YouTube player screen D](https://mobbin.com/screens/e558b84a-dd31-4459-9b2a-78b5f1db0c78)
- [YouTube player screen E](https://mobbin.com/screens/d090eb1c-f195-483a-a894-9c8947f68423)

## Delivery slices

1. Done: Expo Router integration, R1 shell, all routes, input dispatcher, Nitro specs and the checks above.
2. Next: the native playback backend and its media source.
3. C++ implementations of the four Nitro objects over Marathon's media, input and credential services, compiled for QNX, and SailTube registered in the R1 image.
4. Google OAuth device authorization in the native auth object, with a registered client ID supplied through build configuration.
5. Shared-element transition coordinator, with QNX animation-driver verification.
6. Rust provider/catalog/cache adapters with explicit auth/quota/policy gates.
7. Playback reliability, accessibility, offline-safe library, performance profiling and physical-device acceptance.
