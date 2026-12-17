set -euo pipefail
mkdir -p "$1"
S=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
cd physical
flags=(-std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -DR1_RAM_POWEROFF -DR1_RAM_RESTART -DR1_SIDEKEY_TEST -DR1_INPUT_TEST -DR1_SENSOR_TEST -DR1_USB_RESTART_ARMED)
cc "${flags[@]}" board-input-test.c input.c sensors.c sidekey.c -o "$S/power-check"
"$S/power-check"
cc "${flags[@]}" -DR1_GADGET_APPS marathon-power-test.c input.c sensors.c sidekey.c -o "$S/marathon-power"
"$S/marathon-power"
