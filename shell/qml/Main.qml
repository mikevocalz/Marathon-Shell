import MarathonOS.Shell
import Nemo.Configuration 1.0
import "./core/FoldLayout.js" as FoldLayout
import QtQuick
import QtQuick.Window

// Local-launch canvas. Pinned to the DS canonical phone artboard
// (marathon-tokens.css .phone: 390×844 = iPhone 14 Pro scaled). With
// MARATHON_FORCE_DPI=160 the shell renders 1:1 with the design — every
// design-px token in the JSX reference == one window-px on screen, so
// visual diffs are pixel-faithful. On QEMU (720×1440) and real phones,
// ScreenMetrics + scaleFactor stretch the design up; the canvas stays
// the reference frame.
Window {
    id: window

    // On the phone the window is the screen: sized so from the start, the
    // shell isn't laid out (and its wallpaper decoded) at 390×844 first.
    readonly property bool fullScreen: Qt.platform.pluginName === "eglfs" || Qt.platform.pluginName === "linuxfb"

    width: fullScreen ? Screen.width : 390
    height: fullScreen ? Screen.height : 844
    visible: true
    title: "Marathon OS - Bandit"  // i18n: not user-facing
    color: MColors.eink ? MColors.background : "#000000"

    ConfigurationValue {
        id: feature
        key: "/marathon/display/foldingFeature"
        defaultValue: ""
    }

    readonly property var layoutInfo: FoldLayout.resolve(width, height, feature.value)
    readonly property rect primaryPane: layoutInfo.primary
    readonly property rect companionPane: layoutInfo.companion
    readonly property bool companionEnabled: layoutInfo.split && SettingsManagerCpp.firstRunComplete && Display.screenOn && !SessionStore.isLocked && !SessionStore.showLockScreen && !shell.showPinScreen && !shell.promptActive && !UIStore.quickSettingsOpen && !UIStore.searchOpen

    MarathonShell {
        id: shell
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
        active: window.companionEnabled
        clip: true
        sourceComponent: CompanionLauncher {
            onLaunch: appId => {
                if (window.companionEnabled)
                    Tasks.launchApp(appId);
            }
        }
    }
}
