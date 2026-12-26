# Extend board support across Broadcom and other SoCs

Proposed for review. Hardware support remains unverified.

## Scope

Start with BCM2712 on Pi 5 and CM5. Keep BCM2711 on Pi 4 as a separate compatibility target. Share the family interface without assuming matching peripheral addresses or display routing.

## Implementation sequence

Separate SoC startup from connector, panel, power and input overlays. Use the existing HackberryPi CM5 overlay as a layering example. Keep NXP, Allwinner and Qualcomm Linux records intact and require independent QNX backend opt-in.

## Acceptance tests

Test Pi 5 HDMI, CM5 panel and Pi 4 separately. Verify an absent touch controller does not disable keyboard input. Reject Pi 5 configuration on Pi 4 and compare existing Linux overlay output.
