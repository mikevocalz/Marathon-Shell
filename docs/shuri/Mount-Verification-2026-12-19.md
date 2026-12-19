# Shuri React Native QNX mount verification — 2026-12-19

This record separates the portable bundle checks from the native mount and device gates. It does not promote any row in `UI-UX-Evidence.csv` to verified.

## Revisions exercised

- Marathon v2 PR 31: `a6da5b9e4c8f8e7f46aec29e5c901c5627103fae`
- Destructive-action confirmation: `9cf28f86237923d579746e899ea81a3806b9730c`
- Pinned integration workflow: `ea0bc46e93ddbfe6fc116abcf8b28327f15e4c7f`
- React Native QNX: `4b62fbd5bca323af510760184fcfa87c2d443226`
- NYC-Tron UI QNX/Qt parity PR 130: `08874605544ab0089c801ad856806cffacb4ecba`

NYC-Tron `main` at `4c781303ff380c25319d4869c496bf171ca715f0` was also used as a negative control. The integration rejected it because that revision does not export `components/overlays/Sheet` through a `qnx` condition. This is intentional: Shuri must not replace the QNX control with the React Native fallback or a QML lookalike.

## Host results

The NYC-Tron QNX branch installed from its frozen lockfile and built all workspace packages with pnpm 12.18.0. With that built workspace, these commands passed from `apps/browser`:

```sh
node tron/check.cjs "$RNQNX" "$TRON_QNX" "$OUT"
node tron/bundle.cjs "$RNQNX" "$TRON_QNX" "$OUT"
```

The mounted-component check exercised the real QNX `Sheet` export plus the native List, IconButton and theme provider at four widths in both appearances. Metro selected the Marathon platform, the React Native QNX view primitives and the NYC-Tron QNX component conditions. Hermes produced `MarathonBrowser.hbc` at 1,236,361 bytes, within the browser's 2 MiB limit.

The manual host's Node-version exception is now closed for this layer of verification. [Shuri QNX integration run 50487811669](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50487811669) repeated the frozen installs, component mount, Metro selection and Hermes compilation on Node 26. It passed at the confirmation revision and produced 1,236,375 bytes of bytecode. The workflow pins both dependency commits and explicitly labels the native and device gates it does not cover.

## Gates still open

Neither host run had CMake, the QNX SDP nor a physical target. Therefore they do not establish that `rnqnx_react_host` compiled, that the Qt plugin mounted the bytecode, or that input, accessibility, rotation, private browsing and adaptive layouts work on a QNX device. Those checks remain mandatory before the native mount or S18 can be marked verified.
