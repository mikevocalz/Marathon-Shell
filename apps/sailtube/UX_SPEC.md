# SailTube R1 UI/UX specification

## Status

This is the design target. The built app (see README.md, "What exists today") covers part of it:

- Every screen is a compact top rail over one single-column list of 64-unit rows. There is no bottom tab bar and no lower action rail except the player's transport row.
- Home lists Search, Library, Settings and the feed, with a 16:9 thumbnail per video. Continue Watching, the featured card and skeletons are not built.
- Search has the field, recent queries for this run and result rows. Remote suggestions are not built.
- The player has the picture at full width, a seek rail, title and channel, Play/Pause (56 units) between two 10-second seek buttons (44 units), and Full screen. The options sheet has captions, picture quality, speed, the wheel-step setting and Go to channel. Controls stay visible outside full screen. A queue is not built, and the seek rail does not take touches.
- Full screen turns a landscape picture to fill the portrait panel. The wheel seeks and shows a thin progress line, the side button plays or pauses, and a tap or Back leaves.
- The wheel moves the focused row one row per detent, without acceleration, and seeks 5 seconds per detent in the player, or 1 second with the setting on. Nothing is kept between runs.
- Pairing shows the URL, the code and the expiry time. There is no QR code and no copy action.

## Canvas and layout

The R1 panel is 480 × 640 px in portrait, a 3:4 canvas. The sources on this branch agree:

- `platforms/rabbit-r1/qnx/src/devices/qnx/bridge.h:6`: the shared frame is `uint32_t frame[640][480]`, 640 rows of 480 px.
- `platforms/rabbit-r1/qnx/src/devices/qnx/Home.qml:19-20`: the QNX shell window is 480 wide and 640 high.
- `devices/rabbit/r1/BRINGUP.md:97-98`: Rabbit's Linux panel driver sets `FRAME_WIDTH` to 480 and `FRAME_HEIGHT` to 640.
- `platforms/rabbit-r1/qnx/src/devices/qnx/R1Theme.qml:20-27`: the panel is 277.8 ppi and the UI runs at 180 dpi, so one Tron unit in the QML shell is 1.125 px. At 277.8 ppi, 1 px is 0.0914 mm and the glass is about 44 × 58.5 mm.
- `platforms/rabbit-r1/config/marathon-shell-session:19-20`: the R1 Linux session sets `MARATHON_DEVICE_ID=rabbit-r1` and `MARATHON_FORCE_DPI=180`.

These numbers are provisional. `devices/rabbit/r1/BRINGUP.md:105-107` lists the 480 × 640 portrait canvas and 180 dpi as preview choices that still need device evidence, and the branch has no `device.toml` for the R1 yet.

While the software keyboard is open, the R1 shell turns the scene to landscape, 640 × 480 (`shell/qml/core/FoldLayout.js:90-94`, `Home.qml:24`). Search has to work in that orientation too.

SailTube sizes are React Native layout units. The Fabric host passes Qt's logical size and `devicePixelRatio()` (`platforms/rabbit-r1/qnx/src/devices/qnx/browser/react/FabricBar.cpp:66,170`) and nothing on the R1 sets a Qt scale, so one unit is probably 1 px. Nobody has checked that on a device. If it holds, a 44-unit target is 4.0 mm and a 56-unit target is 5.1 mm, both under a 7 mm touch floor, which is 77 px on this panel.

Design for the portrait canvas and query the active device profile at runtime. Use safe-area insets. Test the 480 × 622 viewport with the shell’s Home strip visible. Validate at 480 × 640 physical pixels, at 640 × 480 with the keyboard open, and at smaller simulator sizes. Keep content density stable across sizes by scaling spacing and typography through Tron tokens, not by clipping a phone layout.

The default screen frame has:
- compact top rail: back/context, screen title and one status affordance;
- content area: one primary focus region;
- lower action rail: no more than three visible primary actions;
- transient overlays: queue, captions, playback settings and contextual menus.

Do not add a persistent bottom tab bar. It takes height from a 640 px canvas that the video, seek rail and transport row already share. Use a compact top-level home/search/library route switch and keep the player one action away.

## Home

1. Top row: app mark/title and search affordance.
2. Continue Watching: one prominent compact row with thumbnail, progress and title.
3. Featured: one full-width 16:9 card, uncropped (480 × 270 px edge to edge on the R1), with title and channel below.
4. For You: single-column list with 16:9 thumbnail, two-line title and compact channel/age metadata.
5. The next item must be partially visible to communicate scrollability without making the layout feel cramped.

Use skeletons only for thumbnail/text regions actually loading. Cached titles and playback progress appear immediately. Empty and offline states have one clear retry or search action.

## Search

- Search field is the first focus target.
- Show recent queries before the first query; do not prefetch network results on empty input.
- Debounce remote suggestions, cancel the previous request on each new query and retain a local recent-query result.
- Search results use a compact horizontal row: thumbnail, title, channel and duration. The whole row is one activation target.
- Hardware keyboard input, wheel focus and the R1 action button remain usable while the software keyboard is visible.
- Search history is local and user-clearable.

## Player

- Video surface spans the full width at the top of the canvas. For 16:9 that is 480 × 270 px, about 42% of the 640 px height, which leaves about 370 px for the seek rail, title, channel row and transport row. Keep a stable aspect-fit/crop policy chosen from stream metadata. Avoid layout jumps when metadata arrives.
- Controls appear on interaction and fade after a short idle period; reduced-motion and always-show-controls preferences override the fade.
- Central play/pause target is at least 56 units. Seek backward/forward are separate 44+ unit targets.
- A thin seek rail sits below the surface with a large draggable thumb and a high-contrast buffered segment.
- Title is limited to two lines; channel and playback status share a compact row.
- Secondary actions live in a bottom sheet: queue, captions, playback speed, quality, share/open externally.
- Queue and captions overlays preserve the playback surface and current playback position.
- Audio-only/background mode is exposed only when native audio focus and lifecycle behavior are supported.

## Google / YouTube account pairing

- Settings → Account presents a clear signed-out state and a single **Connect YouTube** action.
- The pairing route shows Google's exact returned verification URL and case-sensitive user code in large, high-contrast Tron typography. Include a QR code only when the runtime can reliably render it; never make QR the only path.
- Keep the screen focused: pairing instructions, code, expiry/countdown, and one cancel action. Avoid dense OAuth jargon.
- Waiting state communicates **Waiting for approval on your phone** with a restrained progress indicator. Do not imply approval until the token endpoint confirms it.
- On success, show account display name/avatar and a connected indicator. Never render tokens or raw OAuth responses.
- Denied, expired, offline and cancelled states have distinct plain-language messages and a retry action where appropriate.
- Wheel moves focus between actions; hardware Back cancels the active device authorization before leaving the route.
- Disconnect is available from Account settings and requires a clear confirmation. Local credentials are cleared even if remote revocation cannot be reached.

## Focus and hardware semantics

Focus order is deterministic and follows visual reading order. Focus rings use Tron focus tokens and remain visible in reduced motion. On screen transitions, restore focus to the originating control when returning from an overlay.

The physical wheel is context-sensitive:
- Home/search/library list: scroll one item at a time with acceleration after sustained rotation.
- Player: seek in 5-second increments; long press or a dedicated focus state switches to 1-second increments.
- Queue: reorder only after explicit activation of reorder mode; otherwise the wheel scrolls.
- Text input: wheel moves the caret/selection only if the platform input method explicitly owns that event; otherwise it does not seek or scroll the page.
- Account pairing: wheel navigation changes focus only; it must not alter or truncate the user code.

All hardware events are translated once in the native input adapter and delivered as semantic actions. Avoid parallel QML and React Native event handlers for the same key.

## Motion, feedback and accessibility

- Motion is short, purposeful and interruptible. No perpetual ambient animation.
- Use Tron motion tokens; disable nonessential transitions when reduced motion is enabled.
- Every icon-only control has a meaningful accessibility label and a minimum hit area.
- Announce loading, playback failure, buffering, captions state and queue changes.
- Haptics are subtle and only used for confirmed actions; no vibration on every wheel tick.
- Contrast must remain readable in both Tron light/dark schemes and under outdoor glare.

## State model

Use Zustand slices for route/focus, feed/search, queue and player UI state. Keep high-frequency playback clock and decoder state native; publish a coalesced progress snapshot to JS. Do not put frame-by-frame progress in the global store.

Represent asynchronous requests with discriminated states (idle/loading/ready/error), request IDs and cancellation. A stale search or stale player response must never overwrite the current route or media item. Account presentation state in Zustand is non-secret only; OAuth credentials and device codes are owned by the native auth boundary.

## Expo Router route and transition contract

Expo Router is required and owns the route tree, route params, screen lifecycle and Back history. The root layout is a `Slot`, because the pinned React Native QNX has no native stack navigator. Keep the native playback controller persistent above route content so pushing a new route never implicitly destroys playback. The Watch route selects the active media by stable ID; comments/replies/queue may be nested routes or presentation overlays, but must preserve the same player session.

Screen-level enter and exit animations are not available without a stack navigator. Use a separate shared-element coordinator for thumbnail/video geometry, title/channel continuity, focus transfer and native surface readiness. Do not duplicate Expo Router route identity in Zustand; Zustand stores only overlay/presentation intent and focus restoration targets. Hardware Back dismisses the active overlay first, then delegates to Expo Router.

Native-stack/Reanimated shared-element transitions are an optional optimization, not a prerequisite: the documented React Navigation implementation is experimental and its docs do not establish QNX support. Verify the exact Expo Router, React Native QNX, Fabric, Reanimated and native-stack versions on the R1. If unsupported, retain Expo Router and use a QNX-supported animation driver for shared-element choreography. No Expo Modules, handwritten JSI or second router.
