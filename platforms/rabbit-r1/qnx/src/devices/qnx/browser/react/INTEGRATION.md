# Shuri controls on the Marathon target

The Fabric surface owns the dock, address shortcuts, NYC-Tron search actions and list-style browser panels. While editing, it receives match count, position and a tab-switch flag. The address editor previews the selected URL locally. Search actions require the mounted surface. Qt owns the web renderer, active address editor, keyboard rotation, browser state, panel models and R1 input. NYC-Tron's QNX `Sheet` and `List` exports render tabs, menu, history, bookmarks, shortcuts and confirmation panels; Qt retains the shortcut editor's native text fields. Hermes receives navigation availability, page and busy flags, the tab count, the wheel focus index, dimensions and the system appearance. It sends a restricted action name and the corresponding numeric search revision back to Qt. Qt drops queued actions from earlier queries, previews or panels. While previewing, wheel steps cycle matches and pressing selects. Editing retains cursor control outside preview. The dock interface carries no address, browsing history, credential or page script; panel rows are bounded display labels and safe origins.

## Component choices

The build resolves the native exports from the installed NYC-Tron workspace and verifies the preferred component paths against its registry.

- `@nyc-tron/ui/components/IconButton` supplies each accessible button, disabled state and press handling. The app supplies the reference paths as image children. React Native's existing base64 utility passes them to the framework's cached Qt image provider. The target does not include the optional RNSVG backend needed by `@nyc-tron/icons/native`.
- `@nyc-tron/ui/components/theme/TronThemeProvider` supplies the resolved theme and native scoped variables. `@nyc-tron/core/theme` and `@nyc-tron/core/presets/tron` provide the validated appearance presets and the app's footer overrides. The existing Marathon platform resolves the OS appearance in the Qt owner. The controls read the provider's semantic colors and shape values. The provider uses the installed Uniwind native ScopedVariables implementation.
- `AdaptiveDock` lays out workspace panels. Its minimum workspace alone exceeds the R1 dock height. The toolbar uses a single row of five IconButtons. Integer cell boundaries account for any remaining pixel in landscape.
- `SearchBar` does not expose the native editor's cursor and selection, R1 keyboard or wheel integration. The existing Qt text owner retains them. NYC-Tron's QNX `Sheet` renders list panels from that owner's bounded model. The shortcut editor, page progress, empty pages and failures remain in the enclosing Qt surface.
- The native adapter reuses the current Hermes runtime and resizes the surface on geometry changes. It detaches pointer dispatch when hidden. The target framework has its optional OS accessibility bridge disabled. The QML owner exposes the dock labels to Qt. Hardware screen-reader behavior requires separate testing.

## Reproduce the checks

Use the same React Native QNX and NYC-Tron workspaces as the browser build, with their dependencies and compiled distribution directories in place. Keep the output on the QNX drive.

```sh
node check-dock.cjs "$RNQNX" "$TRON" "$OUT/shuri-fabric"
node bundle.cjs "$RNQNX" "$TRON" "$OUT/shuri-fabric"
```

The first command checks JavaScript types against React Native, Marathon and Tron declarations, tests integer hit areas, then mounts the installed components with React's test renderer and simulated native primitives. The second command builds Metro's Marathon target and compiles the Hermes bytecode. The QNX SDK step in the [browser build](../README.md) separately compiles the C++ adapter. Include the generated license notices in the image alongside the framework notices.

## Address editing

The same Fabric surface moves under the focused address field. With no matches it presents up to seven URL shortcuts from address-keys.js. The list shortens with available width to keep targets at least 44 units wide with eight-unit gaps. Qt uses the same layout for accessibility actions and sends only fixed commands to the system keyboard. Builds without Fabric retain the system keyboard and omit this shortcut row.

For any nonempty draft the surface reserves a Search or Go action, including in private mode and when no matches exist. The action replaces trailing shortcuts as needed. A draft revision invalidates older presses even when the match list stays empty. With local matches, the action sits beside Review. A preview never submits the address as a web search. Only the action type and result metadata cross the bridge. The browser resolves addresses and searches locally before handing navigation to the renderer.

Run tests/check-search-qt.py from the QNX directory with PySide6 Essentials and QT_QPA_PLATFORM=offscreen. The test uses the Qt browser, keyboard and accessibility actions with a recording board that blocks network requests. The offscreen artwork fixtures run without Fabric. Their captures check the start page and sheet layout only.
