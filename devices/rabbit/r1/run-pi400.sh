#!/bin/sh
set -eu
d=$(cd "$(dirname "$0")" && pwd)
qt=${MARATHON_QT_ROOT:-/data/qt612-qual}
export LD_LIBRARY_PATH=$qt/lib:/data/pi400-graphics-compat/lib/dll:/data/pi400-graphics-compat/usr/lib:/data/pi400-graphics-compat/usr/lib/graphics/rpi4-drm:/usr/lib
export QT_FORCE_STDERR_LOGGING=1
export QT_PLUGIN_PATH=$qt/plugins
export QML_IMPORT_PATH=$d/qml:$qt/qml
export QT_QPA_PLATFORM=qnx:no-fullscreen
export QT_QPA_FONTDIR=/usr/share/fonts/dejavu
export QT_QPA_PLATFORM_PLUGIN_PATH=$qt/plugins/platforms
export QT_QUICK_BACKEND=software
export QML_DISABLE_DISK_CACHE=1
# QNX sh treats an empty "$@" as unset under nounset.
set +u
exec "$d/bin/marathon-compact-probe" "$@"
