import MarathonOS.Shell
import QtQuick
import Nemo.Configuration 1.0
import "./core/FoldLayout.js" as FoldLayout
import QtQuick.Window

// Embedded targets start at panel size. Desktop previews remain resizable.
Window {
    id: window

    readonly property bool compact: typeof DeviceProfile !== "undefined" && !!DeviceProfile.compact
    readonly property bool panel: ["eglfs", "linuxfb", "hwcomposer", "qnx"].indexOf(Qt.platform.pluginName) >= 0
    readonly property bool tabletPreview: Qt.application.arguments.indexOf("--tablet-preview") >= 0
    readonly property bool foldPreview: Qt.application.arguments.indexOf("--fold-preview") >= 0
    property string posture: "book"
    property int hingeGap: 0

    width: panel ? Screen.width : tabletPreview ? 1280 : foldPreview ? 884 : compact ? 640 : 390
    height: panel ? Screen.height : tabletPreview ? 800 : compact ? 480 : 844
    Component.onCompleted: if (compact && Qt.platform.pluginName === "wayland" && Qt.application.arguments.indexOf("--rabbit-nested") >= 0)
        showFullScreen()
    visible: true
    title: "Marathon OS - Bandit"  // i18n: not user-facing
    color: MColors.contentBackground

    ConfigurationValue {
        id: feature
        key: "/marathon/display/foldingFeature"
        defaultValue: ""
    }
    readonly property var layoutInfo: foldPreview ? FoldLayout.simulate(width, height, posture, hingeGap) : FoldLayout.resolve(width, height, feature.value)
    readonly property rect primaryPane: layoutInfo.primary
    readonly property rect companionPane: layoutInfo.companion

    // Reflow the same shell. Never re-create a focused app during a fold.
    MarathonShell {
        id: shell
        x: window.primaryPane.x
        y: window.primaryPane.y
        width: window.primaryPane.width
        height: window.primaryPane.height
        clip: window.layoutInfo.split
        focus: true
    }

    Loader {
        x: window.companionPane.x
        y: window.companionPane.y
        width: window.companionPane.width
        height: window.companionPane.height
        clip: true
        active: window.layoutInfo.split && width > 0 && height > 0 && shell.allowCompanion
        visible: active
        enabled: active
        sourceComponent: CompanionLauncher {
            onLaunch: appId => {
                if (window.layoutInfo.split && shell.allowCompanion)
                    Tasks.launchApp(appId);
            }
        }
    }

    Shortcut {
        enabled: window.foldPreview
        sequence: "F5"
        onActivated: window.posture = "book"
    }
    Shortcut {
        enabled: window.foldPreview
        sequence: "F6"
        onActivated: window.posture = "tabletop"
    }
    Shortcut {
        enabled: window.foldPreview
        sequence: "F7"
        onActivated: window.posture = "crease"
    }
    Shortcut {
        enabled: window.foldPreview
        sequence: "F8"
        onActivated: window.posture = "single"
    }
    Shortcut {
        enabled: window.foldPreview
        sequence: "F9"
        onActivated: window.hingeGap = Math.max(0, window.hingeGap - 4)
    }
    Shortcut {
        enabled: window.foldPreview
        sequence: "F10"
        onActivated: window.hingeGap = Math.min(160, window.hingeGap + 4)
    }
}
