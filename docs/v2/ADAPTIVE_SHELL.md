# Marathon 2.0 display layouts

The shell consumes one folding feature in window-local logical pixels. The board service owns sensor calibration, rotation and the switch between the cover and inner displays. It must republish geometry after a resize or rotation. An empty value, a stale window size or a flat continuous crease keeps the full canvas.

## Try it

Launch the desktop shell with `--tablet-preview` for 1280 × 800. Resize the window to test portrait and narrow split windows. The Hub moves its filters to a persistent source list when both panes fit. Notes retains its existing editor and navigation stacks.

Use `--fold-preview` for an 884 × 844 window. F4 selects a flat inner screen, F5 book, F6 tabletop, F7 a separating crease and F8 an ordinary continuous surface without a fold. F9 and F10 adjust the gap by four logical pixels. Preview mode ignores live posture input.

On a real session the board service can write to `/marathon/display/foldingFeature`. These examples use a shell window of 884 × 844.

```sh
scripts/device/fold-layout.sh VERTICAL 884 844 442 442 FLAT
scripts/device/fold-layout.sh VERTICAL 884 844 442 442 HALF_OPENED
scripts/device/fold-layout.sh VERTICAL 884 844 430 454 FLAT
scripts/device/fold-layout.sh HORIZONTAL 884 844 422 422 HALF_OPENED
scripts/device/fold-layout.sh reset
```

A physical gap remains excluded when the panels lie flat. A zero-width fold can separate content in half-open posture. For a Linux IIO angle channel, see `scripts/device/hinge.py --help`. Its raw thresholds are board-specific. Run it in the shell user's session, restarting with updated geometry after rotation. QNX needs a platform publisher for the same configuration value.

## Type on a foldable

At 1× scale, resize the preview to 634 × 784 and focus a text field. Press F4 to see a split keyboard under a single full-width editor. F8 removes the fold and restores the joined layout at this width. The shell keeps the same input context. A zero-width flat fold is still meaningful to the keyboard, so the device service should publish it when unfolded and clear it on the cover display.

At 412 × 920, press F6 to test a clamshell with both thumb groups below the fold. On a continuous inner screen or the lower pane of a tabletop device the split defaults on from 320 scaled units wide. The keyboard icon joins the halves and the columns icon separates them again. This choice is independent of the wide-screen preference for tablets. A separating vertical fold always keeps the key groups apart.

## Review on hardware

1. Open a note, make an edit and resize through portrait, landscape, book, tabletop and cover sizes. Verify the selection and draft survive.
2. In Hub, choose one account and enable Unread. Change widths with a reply open. Verify the filters and reply persist and that large text keeps its actions reachable.
3. Check the launcher and active frames on both short and tall panes. A companion tap launches in the primary pane. Independent app windows on the companion are outside this change.
4. Open a permission prompt, lock, enter the PIN and unlock. Check that a companion icon cannot launch over the prompt or lock screen. Repeat with the display off and with the quick settings shade open.
5. With reduced motion enabled, navigate the switches by keyboard. Confirm the lower mark tracks the actual switch state and the focus border follows Tab.
6. Check the R1 wheel across both orientations and verify that the same app opens after rotation.

The folding feature resolver, simulated postures and Linux input reader adapt the work in #22 and #23 to the v2 shell and compact launcher.
