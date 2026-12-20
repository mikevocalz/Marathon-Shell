# Search and tab retention

From apps/browser, build with Qt Quick, WebEngineQuick and CMake.

```sh
cmake -S tests/renderer -B /tmp/shuri-renderer
cmake --build /tmp/shuri-renderer
QT_QPA_PLATFORM=offscreen /tmp/shuri-renderer/shuri-renderer "$PWD/tests/renderer/SearchSwitch.qml"
```

The fixture loads local HTML into a real off-the-record Qt WebEngine view.
It checks that both search paths choose the open tab over a duplicate bookmark
without navigating, reloading, losing the form draft or resetting scroll.
The tab model is a fixture. The QNX mount, physical input and device lifecycle
need separate verification.
