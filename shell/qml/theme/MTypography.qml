pragma Singleton
import QtQuick
import Sailfish.Silica 1.0 as Silica

QtObject {
    property FontLoader _phosphorThin: FontLoader {
        source: Qt.resolvedUrl("../ui/fonts/Phosphor-Thin.ttf")
    }
    property FontLoader _phosphorBold: FontLoader {
        source: Qt.resolvedUrl("../ui/fonts/Phosphor-Bold.ttf")
    }
    readonly property string iconFontThin: _phosphorThin.name
    readonly property string iconFontBold: _phosphorBold.name

    // Load the bundled faces even on images without a fontconfig cache.
    readonly property FontLoader archivo: FontLoader {
        source: Qt.resolvedUrl("fonts/Archivo-Variable.ttf")
    }
    readonly property FontLoader grotesk: FontLoader {
        source: Qt.resolvedUrl("fonts/SpaceGrotesk-Variable.ttf")
    }
    readonly property FontLoader monoRegular: FontLoader {
        source: Qt.resolvedUrl("fonts/SpaceMono-Regular.ttf")
    }
    readonly property FontLoader monoBold: FontLoader {
        source: Qt.resolvedUrl("fonts/SpaceMono-Bold.ttf")
    }
    readonly property string displayFamily: "Archivo"
    readonly property string fontFamily: "Space Grotesk"
    readonly property string monoFamily: "Space Mono"
    readonly property bool fontsReady: archivo.status === FontLoader.Ready && grotesk.status === FontLoader.Ready
                                      && monoRegular.status === FontLoader.Ready && monoBold.status === FontLoader.Ready
    readonly property int sizeHubHeading: Math.round(30 * unit)
    readonly property int sizeCompactClock: Math.round(64 * unit)

    // ── Type scale — design-system roles ──────────────────────
    // Body is Silica's body size; the other roles keep their ratio to it,
    // so shell text matches app text at every density and user scale.
    readonly property real unit: Silica.Theme.fontSizeMedium / 17
    readonly property int sizeTitle1: Math.round(34 * unit)
    readonly property int sizeTitle3: Math.round(22 * unit)
    readonly property int sizeHeadline: Math.round(17 * unit)
    readonly property int sizeBody: Math.round(17 * unit)
    readonly property int sizeFootnote: Math.round(13 * unit)
    readonly property int sizeCaption: Math.round(12 * unit)
    readonly property int sizeEyebrow: Math.round(11 * unit)

    // ── Weights ──────────────────────────────────────────────
    readonly property int weightThin: 100
    readonly property int weightNormal: 400       // Body, Callout, Footnote
    readonly property int weightMedium: 500       // Title 3, Subhead, Caption, Mono
    readonly property int weightDemiBold: 600     // Headline
    readonly property int weightBold: 700         // Eyebrow (UPPERCASE)

    // ── Legacy aliases (kept while components migrate) ───────
    // Map old abstract sizes to the nearest semantic role.
    // Remove once every consumer references the role names.
    readonly property int sizeXSmall: sizeCaption    // 12
    readonly property int sizeSmall: sizeFootnote   // 13
    readonly property int sizeLarge: sizeHeadline   // 17 (was 18)
    readonly property int sizeXLarge: sizeTitle3     // 22 (was 24)
}
