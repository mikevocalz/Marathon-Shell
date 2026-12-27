# Launcher wheel input

Set MARATHON_WHEEL_INPUT in the shell environment. The Rabbit R1 defaults to keys.
Other devices default to off, including small touch-only panels.

| Value | Device output |
| --- | --- |
| keys | Up or Down press and release per detent |
| angle | Vertical mouse wheel, 120 angle units per detent |
| screen | QNX Screen wheel, 10 angle units per detent |
| off | No launcher wheel shortcuts |

Choose one encoding, including on hardware that emits both. Return selects.
The shell listens on the home grid. Apps handle their own input while open.
This setting does not change the standalone R1 board sensor or inject events into another process.

For each device record image, orientation and input encoding. Turn ten steps forward,
reverse immediately, cross a page, then open an app. Check that the launcher stays
still behind the app, lock screen, keyboard, search and Quick Settings. Repeat after
rotation and resume. Verify touch scrolling and a partial last page separately.
