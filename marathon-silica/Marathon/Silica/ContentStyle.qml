pragma Singleton
import QtQuick
import Sailfish.Silica as S

QtObject {
    // One Marathon scaled unit, the shell's Constants.scaleFactor. Marathon
    // sets Keel's pixelRatio to half of it (marathon-shell-native ambience.rs),
    // so Keel's 70 px itemSizeExtraSmall is 35 units on every device.
    readonly property real scaledUnit: 2 * S.Theme.pixelRatio
    // Smallest touch area for a control (docs/v2/UI_SPEC.md: 44-48 units).
    readonly property real minimumTouchTarget: 44 * scaledUnit
    // Window size classes in scaled units (Material 3 / Android window size
    // classes): compact < 600, medium < 840, expanded < 1200, else large.
    readonly property real mediumWidth: 600 * scaledUnit
    readonly property real expandedWidth: 840 * scaledUnit
    readonly property real largeWidth: 1200 * scaledUnit

    // Camera and media content need fixed contrast independent of ambience.
    readonly property color mediaBackground: "#000000"
    readonly property color mediaForeground: "#ffffff"
    readonly property color mediaOverlay: Qt.rgba(0, 0, 0, 0.6)

    // Keep covers and width estimates aligned with TerminalRenderer's fallback.
    readonly property string monospaceFamily: {
        const available = Qt.fontFamilies();
        for (const family of ["JetBrains Mono", "Cascadia Code", "Fira Code", "Roboto Mono", "Courier New"]) {
            if (available.indexOf(family) !== -1)
                return family;
        }
        return "Monospace";
    }
}
