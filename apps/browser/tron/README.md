# Shuri search on Marathon

The Fabric surface runs NYC-Tron search, start and panel controls inside the browser plugin. The existing WebEngine layer exposes BrowserData to a Qt Quick owner. That owner retains text, results, current profile and menu actions. Hermes receives bounded presentation state plus a revision. Actions echo that revision so an old tap cannot select a newer result. The accessibility nodes in SearchAccessibility expose search actions on builds with the framework's experimental accessibility bridge off.

When the bridge is present, the editor uses NYC-Tron for local results and explicit Go or Search actions. The unedited address offers saved and recent destinations. Private sessions only allow explicit submission of typed input. Reviewing a match disables submission until the user returns to editing. Below 220 units of width or 44 units of height, the native keyboard can still submit the text.

When a page fails or the renderer crashes, the same runtime presents Try again or Reload above the address bar. Qt keeps the destination and failure details local. Only a recovery type and the usual versioned layout state cross the bridge. Changing the tab, target, layout or active overlay invalidates queued actions. Ctrl+R and the Qt accessibility action use the same dispatch path. If the optional host cannot mount, the browser keeps its existing native recovery controls.

The main browser menu uses NYC-Tron's actual QNX `Sheet` and `List` exports. The Fabric surface expands to the full page while the sheet is open so the QNX modal receives the real adaptive window size. Qt sends only bounded labels, details and disabled states, validates the selected row against its current action model, and rejects stale indices. The old DockedPanel is a non-Fabric fallback, not the production QNX control.

## Local start page

On a Fabric build select **Settings → Home page → Shuri start page**. The existing blank homepage uses this view. Existing remote homepage choices are preserved. The page is also reachable by entering `about:blank`. It needs at least 360 × 560 logical units. The local artwork, clock and private indicator stay in Qt. The ten actions use NYC-Tron IconButton on the existing Hermes surface. Qt owns navigation, editing, and the accessible action tree. No shortcut site is contacted until the user selects it.

Verify a cold launch, private tab, keyboard focus, rotation during a press, and returning from History and Tabs. Compare portrait and landscape, both system appearances and a short window. Check that the dock disappears on navigation and only one press is delivered. The mounted React tests and offscreen Qt bridge tests exercise the two sides separately. A combined Qt/Fabric run is still required.

## Build

Use the full React Native QNX host workspace with React Native 0.88.1 and its installed dependencies, a built NYC-Tron workspace, Qt 6.11.1 or newer with WebEngine, CMake 3.31.9 or newer, and the regular Marathon build dependencies. Supply the two workspace paths to the existing Marathon app build. For a Linux host the additional CMake arguments are

```sh
-DSHURI_RN_ROOT="$RNQNX" -DSHURI_TRON_ROOT="$TRON" \
-DBUILD_TESTING=ON -DRNQNX_BUILD_HERMES=ON -DRNQNX_FETCH_REACT_NATIVE_DEPS=ON \
-DRNQNX_REQUIRE_FULL_HOST_RENDERER=ON -DRNQNX_ENABLE_HOST_SANITIZERS=OFF
```

Build the browser target and install the app and its QML plugin together. The plugin embeds the release bytecode as a Qt resource. Keep the generated third-party notices with the deployment. QNX configuration requires both paths; non-QNX host builds may leave both unset to exercise the fallback. Setting only one path fails configuration.

On QNX, the browser target enables the workspace's cross-built Hermes and full React/Fabric graph before adding it. Do not pre-add the React Native QNX workspace with that graph disabled. The configure step must produce `rnqnx_react_host`; a portable bundle or a passing component test is not a native mount.

## Host checks

Run from apps/browser with an absolute output directory outside the source tree.

```sh
node --test tests/local-search.test.cjs
QT_QPA_PLATFORM=offscreen python3 tests/check-search-qt.py
node tron/check.cjs "$RNQNX" "$TRON" "$OUT"
node tron/bundle.cjs "$RNQNX" "$TRON" "$OUT"
```

The Qt check requires PySide6 Essentials. It exercises the editor owner and Qt accessibility actions against a recording bridge. The React test mounts the native Tron exports using test primitives. Verify the combined plugin separately with real input, rotation, private browsing, keyboard visibility, touch cancellation and screen readers before release.
