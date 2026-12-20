# Shared states, size classes and 44-unit targets: before and after

Each image puts the CI capture before the change (left) beside the capture after it (right). The images were scaled down and reduced to 256 colours.

- Before: CI run 50549205636 on `ed4c5fdd`. That is v2 `935b4323` plus the capture-harness commits only.
- After: CI run 50573154063 on `c4865152`.

Both runs render offscreen with Qt 6.12.1, Keel `0df499bf` and Keel `pixelRatio` 1. One scaled unit is 2 px in every frame. These are host renders: they do not prove touch, legibility on a panel, or frame pacing.

| Image | What changed |
|---|---|
| `F5-phone-incoming-clamshell-412x920-before-after.png` | The caller name no longer breaks inside "International". Answer is 50 units tall with a visible edge. |
| `F2-phone-incoming-q25-720x720-before-after.png` | Same changes, on the square keyboard phone |
| `F4-phone-incoming-landscape-1280x800-before-after.png` | Message, Decline and Answer form one centred group, no longer spread to the window edges |
| `F6-phone-incoming-resized-1366x700-before-after.png` | Same changes, in a resized desktop window |
| `F3-notes-task-large-oneplus6-1080x2280-before-after.png` | 540 units is compact, so Notes keeps one pane. Before, it split into a 380 px task column and an empty editor. |
| `F6-notes-workspace-desktop-1024x768-before-after.png` | 512 units is compact, so Notes shows one pane |
| `F2-notes-workspace-q25-720x720-before-after.png` | The section buttons draw an opacityLow edge |
| `F2-developer-input-q25-720x720-before-after.png` | "Reset readings" draws an opacityLow edge and has a 44-unit touch area |
| `F2-pilot-main-q25-720x720-before-after.png` | The Copy button draws an opacityLow edge |
| `F4-mail-inbox-landscape-1280x800-before-after.png` | No layout change: 1280 px at pixelRatio 1 is 640 units, the medium class. The list-detail split starts at 840 units, and no capture profile is that wide at pixelRatio 1. `tst_emailapp` covers the split. |

The harness captures only the fixture default state of each screen. The new empty, loading, error and permission states are covered by tests, not captures.
