# Shuri R1 React Native QNX integration — 2026-12-19

This record separates the reproducible component and bytecode checks from the native QNX build and physical R1 gates. It does not promote any row in `UI-UX-Evidence.csv` to verified.

## Revisions exercised

- Rabbit R1 PR 32 browser integration: `629e3003ef39b143889f9d4afea1031b652ac3df`
- Rabbit R1 PR 32 confirmation follow-up: `0952a9fa3d258bf759a92a1aa094d080716df54e`
- Pinned integration workflow: `60fca017e7dca8bc399cb83ea3c42f7e4b7a6eca`
- React Native QNX: `4b62fbd5bca323af510760184fcfa87c2d443226`
- NYC-Tron UI QNX/Qt parity PR 130: `08874605544ab0089c801ad856806cffacb4ecba`

PR 32 now carries the same browser mount, approved mountain and clock assets, local start controls, search bridge, tab and library panels, settings, recovery and privacy redaction as the Marathon v2 branch. On QNX, configuration requires the React Native QNX and built NYC-Tron workspaces; the production path cannot substitute the old QML controls when those inputs are missing.

## Reproducible host results

[Shuri QNX integration run 50487815295](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50487815295) passed on Node 26 with frozen React Native QNX and NYC-Tron lockfiles. It mounted the actual QNX `Sheet` plus NYC-Tron List, IconButton and theme controls at four widths in both appearances, selected the Marathon and React Native QNX Metro conditions, and produced 1,236,375 bytes of Hermes bytecode within the 2 MiB limit.

The pre-push checks also passed 11 browser logic tests and the offscreen Qt owner scenarios for search, recovery, start, panels, screen-reader actions, stale dispatch, private transitions, tablet keyboard navigation and inactive-page guards. The QML files matched Qt 6.10 formatting. [CI run 50482444678](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50482444678), format, native UI consistency and APK research checks passed on the R1 integration and confirmation revision.

## Linux R1 shell host evidence

[R1 host job 156076073583](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50581678897/job/156076073583) built and linked the Linux R1 shell host on Qt 6.12.1, passed 7/7 shell tests and produced nine 480 × 640 frames for each requested appearance fixture. The manifest records that day, night and large-text frames are byte-identical because the R1 shell has no appearance or text-size path, and that reduced motion is unavailable. Its self-test visits lock, home, quick settings and tiles; it does not enter Shuri.

This closes a Linux shell link and deterministic capture check only. It is not a QNX build, does not load Keel or the React Native browser surface, and is not display, touch or wheel evidence from an R1.

## Gates still open

The hosted integration check establishes dependency resolution, mounted component behavior, Metro selection and Hermes bytecode. It does not compile `rnqnx_react_host`, link the Qt browser plugin, boot QNX, or exercise the Rabbit display, wheel, touch, keyboard, rotation, screen reader, private profile and system share target. A QNX SDP build and physical R1 evidence remain mandatory before the native mount, R1 matrix columns or S18 can be marked verified.
