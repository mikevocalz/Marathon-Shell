pragma Singleton
import QtQuick

// The R1 QNX shell's token source. The shell theme (shell/qml/theme) imports
// Sailfish.Silica and MarathonOS.Shell, which the QNX image does not ship, so
// this singleton repeats its roles under the same names and values:
//
//   MColors     -> R1Theme.colors        MTypography -> R1Theme.typography
//   MSpacing    -> R1Theme.spacing       MRadius     -> R1Theme.radius
//   MMotion     -> R1Theme.motion        MElevation  -> R1Theme.elevation
//   Constants   -> R1Theme.constants
//
// It adds no colour. Roles that the shell reads from the Keel ambience take
// the values Keel gives a dark ambience on the default wallpaper. Change a
// value in shell/qml/theme first, then here.
QtObject {
    id: theme

    // ── Constants ────────────────────────────────────────────────────────
    // One scaled unit is dpi / 160 px, as in Constants.scaleFactor. The R1
    // Linux session pins 180 dpi (marathon-shell-session, marathon.r1=1;
    // devices/rabbit/r1/BRINGUP.md), so both R1 shells agree on a unit:
    // 1.125 px, 0.103 mm on the 277.8 ppi panel. 44 units are 4.5 mm.
    component ConstantRoles: QtObject {
        readonly property real dpi: 180
        readonly property real baseDPI: 160
        readonly property real scaleFactor: dpi / baseDPI
        readonly property real statusBarHeight: Math.round(28 * scaleFactor)
        readonly property real touchTargetMinimum: Math.max(44, Math.round(45 * scaleFactor))
        readonly property real touchTargetIndicator: Math.round(50 * scaleFactor)
        readonly property real touchTargetSmall: Math.round(60 * scaleFactor)
        readonly property real touchTargetMedium: Math.round(70 * scaleFactor)
        readonly property real touchTargetLarge: Math.round(90 * scaleFactor)
        readonly property real inputHeight: Math.round(48 * scaleFactor)
        readonly property real appIconSize: Math.round(64 * scaleFactor)
        readonly property real iconSizeSmall: Math.round(20 * scaleFactor)
        readonly property real iconSizeMedium: Math.round(32 * scaleFactor)
        readonly property real iconSizeLarge: Math.round(40 * scaleFactor)
        readonly property real iconSizeXLarge: Math.round(64 * scaleFactor)
    }
    readonly property ConstantRoles constants: ConstantRoles {}

    // Scale a design value the way the shell's owners do.
    function u(value) {
        return Math.round(value * constants.scaleFactor);
    }
    // Inline components cannot see this file's ids, so each one that scales
    // takes the factor as a property.

    // ── MColors ──────────────────────────────────────────────────────────
    component ColorRoles: QtObject {
        readonly property color contentBackground: "#000000"
        readonly property color contentForeground: "#ffffff"
        readonly property color night: "#06121f"
        readonly property color inkGlass: Qt.rgba(night.r, night.g, night.b, 0.82)
        readonly property color keyboardBackground: Qt.rgba(night.r, night.g, night.b, 0.97)
        readonly property color brandStart: "#1de9b6"
        readonly property color brandEnd: "#00bfa5"
        readonly property color brandGlow: "#1dbfa5"
        readonly property color airQualityGood: "#7fd3a0"
        readonly property color airQualityModerate: "#ffd36b"
        readonly property color airQualitySensitive: "#ff9b53"
        readonly property color airQualityUnhealthy: "#ff5e57"
        readonly property color airQualityVeryUnhealthy: "#b48cff"
        readonly property color sunMarker: "#ffd36b"

        function scrim(opacity) {
            return Qt.rgba(contentBackground.r, contentBackground.g, contentBackground.b, opacity);
        }
        function onContent(opacity) {
            return Qt.rgba(contentForeground.r, contentForeground.g, contentForeground.b, opacity);
        }

        readonly property color elev0: "#040404"
        readonly property color elev1: "#0a0a0b"
        readonly property color elev2: "#121213"
        readonly property color elev3: "#1c1c1d"
        readonly property color elev4: "#282829"
        readonly property color elev5: "#353536"

        // Keel Theme on a dark ambience: primary white, secondary #bababa
        // (keel/silica/tests/screenshots/reference/SOURCES.md), highlight
        // from the default wallpaper, Pulse (#7df0d4 in ambience.rs).
        readonly property color marathonTeal: "#7df0d4"
        readonly property color marathonTealBright: Qt.lighter(marathonTeal, 1.2)
        readonly property color tealHalo: Qt.rgba(marathonTeal.r, marathonTeal.g, marathonTeal.b, 0.18)
        readonly property color selectionWash: Qt.rgba(marathonTeal.r, marathonTeal.g, marathonTeal.b, 0.10)
        readonly property color textPrimary: "#ffffff"
        readonly property color textSecondary: "#bababa"
        readonly property color textTertiary: textSecondary
        readonly property color textOnAccent: "#000000"
        readonly property color quietEdge: onContent(0.12)
        readonly property color borderGlass: Qt.rgba(1, 1, 1, 0.06)
        readonly property color error: "#EF4444"
        readonly property color warning: "#F59E0B"

        readonly property color background: elev0
        readonly property color text: textPrimary
        readonly property color accent: marathonTeal
        readonly property color border: borderGlass
    }
    readonly property ColorRoles colors: ColorRoles {}

    // ── MTypography ──────────────────────────────────────────────────────
    // The shell's unit is Theme.fontSizeMedium / 17. Without Keel the unit is
    // the scale factor, so body text is 17 units like the rest of Marathon.
    component TypeRoles: QtObject {
        required property real scaleFactor
        readonly property string fontFamily: Qt.application.font.family
        readonly property string bodyFace: "Space Grotesk"
        readonly property string displayFace: "Archivo"
        readonly property string monoFace: "Space Mono"
        readonly property real unit: scaleFactor
        readonly property int emojiSize: Math.round(28 * unit)
        readonly property int diagnosticSize: Math.round(15 * unit)
        readonly property int sizeTitle1: Math.round(34 * unit)
        readonly property int sizeTitle3: Math.round(22 * unit)
        readonly property int sizeHeadline: Math.round(17 * unit)
        readonly property int sizeBody: Math.round(17 * unit)
        readonly property int sizeFootnote: Math.round(13 * unit)
        readonly property int sizeCaption: Math.round(12 * unit)
        readonly property int sizeEyebrow: Math.round(11 * unit)
        readonly property int weightThin: 100
        readonly property int weightNormal: 400
        readonly property int weightMedium: 500
        readonly property int weightDemiBold: 600
        readonly property int weightBold: 700
    }
    readonly property TypeRoles typography: TypeRoles {
        scaleFactor: theme.constants.scaleFactor
    }

    // ── MSpacing ─────────────────────────────────────────────────────────
    component SpacingRoles: QtObject {
        required property real scaleFactor
        readonly property int xs: Math.round(4 * scaleFactor)
        readonly property int sm: Math.round(8 * scaleFactor)
        readonly property int md: Math.round(16 * scaleFactor)
        readonly property int lg: Math.round(24 * scaleFactor)
        readonly property int xl: Math.round(32 * scaleFactor)
        readonly property int xxl: Math.round(40 * scaleFactor)
    }
    readonly property SpacingRoles spacing: SpacingRoles {
        scaleFactor: theme.constants.scaleFactor
    }

    // ── MRadius ──────────────────────────────────────────────────────────
    component RadiusRoles: QtObject {
        required property real scaleFactor
        readonly property int none: 0
        readonly property int sm: Math.round(2 * scaleFactor)
        readonly property int md: Math.round(4 * scaleFactor)
        readonly property int lg: Math.round(6 * scaleFactor)
        readonly property int xl: Math.round(8 * scaleFactor)
        readonly property int squircle: Math.round(14 * scaleFactor)
    }
    readonly property RadiusRoles radius: RadiusRoles {
        scaleFactor: theme.constants.scaleFactor
    }

    // ── MElevation ───────────────────────────────────────────────────────
    component ElevationRoles: QtObject {
        required property ColorRoles ramp
        function getSurface(level) {
            return [ramp.elev0, ramp.elev1, ramp.elev2, ramp.elev3, ramp.elev4, ramp.elev5][level] || ramp.elev2;
        }
        function getBorderInner(level) {
            return Qt.rgba(1, 1, 1, [0.0, 0.04, 0.06, 0.09, 0.12, 0.15][level] ?? 0.06);
        }
    }
    readonly property ElevationRoles elevation: ElevationRoles {
        ramp: theme.colors
    }

    // ── MMotion ──────────────────────────────────────────────────────────
    // The R1 shell has no transitions yet. The role table is here so they
    // can be added by role, with the shell's reduced-motion rule.
    component MotionRoles: QtObject {
        property bool reduceMotion: false
        readonly property int fast: 150
        readonly property int normal: 200
        readonly property int slow: 300
        readonly property int micro: 80
        readonly property int quick: 160
        readonly property int moderate: 240
        readonly property var roles: ({
                microPress: {
                    duration: 80,
                    easing: Easing.OutQuad
                },
                press: {
                    duration: 80,
                    easing: Easing.OutQuad
                },
                tap: {
                    duration: 120,
                    easing: Easing.OutCubic
                },
                hover: {
                    duration: 150,
                    easing: Easing.InOutQuad
                },
                nav: {
                    duration: 220,
                    easing: Easing.Bezier
                },
                hero: {
                    duration: 320,
                    easing: Easing.Bezier
                },
                predictiveBack: {
                    duration: 220,
                    easing: Easing.Bezier
                },
                modal: {
                    duration: 240,
                    easing: Easing.Bezier
                },
                panel: {
                    duration: 300,
                    easing: Easing.Bezier
                },
                sheet: {
                    duration: 320,
                    easing: Easing.Bezier
                },
                entrance: {
                    duration: 220,
                    easing: Easing.Bezier
                },
                pulse: {
                    duration: 1200,
                    easing: Easing.InOutSine
                },
                breathe: {
                    duration: 4000,
                    easing: Easing.InOutSine
                }
            })
        function durationFor(role) {
            return reduceMotion ? micro : (roles[role] || roles.tap).duration;
        }
        function easingFor(role) {
            return reduceMotion ? Easing.OutQuad : (roles[role] || roles.tap).easing;
        }
    }
    readonly property MotionRoles motion: MotionRoles {}
}
