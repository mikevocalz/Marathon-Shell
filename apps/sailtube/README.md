# SailTube for Rabbit R1

SailTube is a Marathon application for finding and watching video on the Rabbit R1. Its catalog is [PeerTube](https://joinpeertube.org), a network of independent video servers with one public API. It takes focused video-first behavior from Sailfish-era players such as [harbour-sailtube](https://github.com/Kuba77cz/harbour-sailtube) as a product reference, and none of their code: that repository has no license file.

## What exists today

Built, under `apps/sailtube/`:

- **Routes** (`app/`): the eleven Expo Router routes in the tree below, in TypeScript, rendered with NYC-Tron components only.
- **Catalog** (`src/catalog/peertube.ts`): the home feed, search, channels, video details, stream choice and captions over the [PeerTube REST API](https://docs.joinpeertube.org/api-rest-reference.html). The home feed comes from one server, `framatube.org` unless changed in Settings. Search asks [Sepia Search](https://sepiasearch.org), Framasoft's index of public servers, or only the chosen server.
- **Player** (`src/player/`): one session above every route, with captions, picture quality, speed and a full screen that turns the picture on the portrait panel.
- **Input** (`src/input/`): one dispatcher for the wheel, the side button, Back and touch, with an overlay stack. `src/input/dispatcher.ts` holds the rules as plain functions.
- **State** (`src/stores/`): Zustand stores only. `check.cjs` fails on `useState` or `useReducer` anywhere in `app/`, `src/` or `native/specs/`.
- **Native half** (`native/cpp/`): C++ for `SailTubePlaybackSession`, `SailTubeHttp` and `SailTubeInput` on Qt Multimedia, Qt Network and Qt Quick, and the mount that runs the bundle in the shell. See [NATIVE_CONTRACT.md](./NATIVE_CONTRACT.md).
- **R1 shell** (`platforms/rabbit-r1/qnx/src/devices/qnx/sailtube/`): a launcher tile, the wheel and side button, the shell's keyboard in the app's fields, a screen that stays on while a picture moves, and sound through the R1 audio worker.

Not built: Google sign-in and the secure store (their screens say so), a queue, and storage. The chosen server, history and preferences last until SailTube closes.

## What is checked, and what is not

```sh
node check.cjs  <react-native-qnx> <nyc-tron-ui> <output dir>
node bundle.cjs <react-native-qnx> <nyc-tron-ui> <output dir>
native/tests/run-tests.sh <build dir>
native/tests/run-app.sh <react-native-qnx> <framework build> <SailTube.hbc> <output dir>
```

The first two need the framework checkout installed (`pnpm@12.26.0 install --frozen-lockfile`) and the NYC-Tron checkout installed and built (`pnpm@12.18.0`).

- `check.cjs`: the state-hook ban, Nitro binding currency, `tsc`, the input and request rules, the PeerTube catalog against recorded answer shapes, and three mounted tests that render the routes through the real `ExpoRoot` in Node.
- `bundle.cjs`: the Metro bundle for the `marathon` platform and its Hermes bytecode, under a 2.5 MiB ceiling.
- `run-tests.sh`: the player and HTTP client on a Linux host with the Qt Quick software backend the R1 shell uses. MP4, HLS, HLS with sound stored apart, seeking, end and replay, captions, rotation, replaced and failed loads, timeouts and cancellation.
- `run-app.sh`: the release bundle in the real React Native host with the real native objects, against a local HTTPS server that answers as PeerTube. CI does not run it, because it needs a full framework build.
- The R1 shell's `SailTubeShell` test covers the shell's side with a stand-in for the app, and `audio/service-test.c` covers app sound in the audio worker.

Not established by anything here:

- A QNX build. The C++ has been compiled on Linux only.
- Anything on a Rabbit R1: decoding speed, picture rate, sound and its delay behind the picture, heat, battery or the network. The R1's Wi-Fi [does not complete a WPA2 handshake yet](../../platforms/rabbit-r1/qnx/network/README.md), so no stream can reach it over the air.
- 60 frames a second. The shell copies each frame to the panel, and `render.h` presents at most about 31 a second while a picture moves. That suits 24, 25 and 30 fps video. More needs a display path that does not copy.
- A live PeerTube server. The tests use recorded shapes and a local server.

### Where the pinned toolchain differs from the first draft of these specs

- **No native stack.** `packages/expo-router-qnx` at the pin substitutes `react-native-screens` with a shim and its README says no stack navigator is provided. The root layout is therefore a `Slot`. Expo Router still owns history, params and Back through its JavaScript stack router, but there are no screen-level enter or exit animations, and a route's component unmounts when another is pushed. List position survives because the focused row lives in the input store.
- **Nitrogen has no QNX or Marathon target.** The bindings come from the pinned repository's own `scripts/nitro-platform-codegen.mjs` (`tools/nitro-codegen.mjs` calls its `parseHybridSpec` and `renderGeneralBinding`). That generator accepts one class per file with `number`, `boolean`, `string`, `string[]`, flat structs, `Promise` returns and callback parameters. It has no unions, no optional fields and no HybridObject return types, so string states cross as plain strings that `src/native/` validates, listeners return a numeric id for `removeListener(id)`, and there is no `SailTubePlayback` factory: `new SailTubePlaybackSession()` opens the session.
- **The Expo Router adapter acts only for the `qnx` platform.** `bundle.cjs` builds for `marathon` and asks the adapter's resolver as `qnx`, so the same shims apply. Nothing is copied from the adapter.
- **NYC-Tron styles with class names and Marathon has no Uniwind compiler.** `src/tron/native-peer.tsx` is what the built NYC-Tron components get as `react-native`; it resolves their class names against the active Tron theme. The mounted test fails on any class name it cannot resolve.

## Non-negotiable architecture

- **Application UI:** React Native QNX, rendered with NYC Tron UI. Qt Quick draws only the decoded picture and its caption, behind the app's views.
- **Routing and navigation:** Expo Router is the canonical route system. Use file-based routes, nested layouts and Expo Router's `Slot` and `router` APIs for screen lifecycle, Back behavior and route params. Do not introduce a parallel React Navigation container or custom route registry.
- **State:** Zustand stores only. Do not introduce React useState, Redux, or a second state container.
- **Native boundary:** Nitro v1 HybridObjects, generated with the pinned `react-native-qnx` platform codegen. No Expo Modules and no handwritten JSI bridge.
- **Native playback:** Qt Multimedia with its FFmpeg backend, decoding in software. React Native owns presentation and intent; native owns decoder, audio focus, surface lifetime and playback session.
- **Catalog:** a TypeScript provider behind `CatalogProvider`, over the native HTTPS client. Transfers do not block the UI thread and are cancellable. Rust is worth adding for a persistent cache or queue, not to parse one page of results.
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
    settings/server.tsx     # the PeerTube server for the home feed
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

## Providers

**PeerTube** needs no key and no account, and its servers publish the media files they serve. SailTube identifies itself in the `User-Agent`, leaves out videos marked sensitive, and downloads nothing for later.

**YouTube** is not a stream source here. Its Data API returns no media address, and its [developer policies](https://developers.google.com/youtube/terms/developer-policies) forbid reaching its video by other means, playing it out of sight, storing it, and recreating its browsing experience. Tools such as yt-dlp are ruled out for that reason. The supported route is YouTube's own embedded player, which needs a browser engine that the R1 image does not have. When it does, the [player rules](https://developers.google.com/youtube/terms/required-minimum-functionality) shape the screen: nothing may cover the player, so SailTube's controls go below it, and it may not be smaller than 200 × 200. At the R1's full width a 16:9 player is 480 × 270, the size YouTube recommends.

Any other provider needs the same review before it is added. Do not bypass DRM, authentication, ads, rate limits or access controls. Never store OAuth refresh tokens in Zustand or ordinary app storage.

## YouTube account authorization

Not needed for anything SailTube plays today. See [AUTH_SPEC.md](./AUTH_SPEC.md) for the full Google OAuth device authorization design, scopes, native token lifecycle, disconnect behavior and acceptance tests.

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

1. Done: Expo Router integration, all routes, input dispatcher, Nitro specs.
2. Done: the PeerTube catalog, the native player and its HTTPS client, and SailTube in the R1 shell.
3. Next: a QNX build of the native half with `export-sdk.py --sailtube`, then first pictures and sound on an R1. This needs Qt Multimedia and its FFmpeg plugin in the image, and a working network.
4. Measure on the R1: decoding at 240p and 360p, picture rate, sound delay, heat. Then set the default quality from the result.
5. Keep the server, history and preferences between runs.
6. A display path that does not copy every frame.
7. Google sign-in and YouTube's embedded player, once a browser engine runs on the R1.
