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
    readonly property bool fullScreen: Qt.platform.pluginName === "eglfs" || Qt.platform.pluginName === "linuxfb" || (rabbit && Qt.platform.pluginName === "hwcomposer")

    readonly property bool simulating: typeof DuoSimulator !== "undefined" && DuoSimulator
    property string posture: "book"
    property int hingeGap: fullScreen ? 60 : 32

    readonly property bool rabbit: !simulating && typeof DeviceProfile !== "undefined" && !!DeviceProfile.rabbitR1
    width: fullScreen ? Screen.width : rabbit ? 640 : simulating ? 812 : 390
    height: fullScreen ? Screen.height : rabbit ? 480 : 844
    readonly property bool nestedRabbit: rabbit && Qt.platform.pluginName === "wayland" && Qt.application.arguments.indexOf("--rabbit-nested") !== -1
    visible: true
    Component.onCompleted: if (nestedRabbit)
        showFullScreen()
    title: "Marathon OS - Bandit"  // i18n: not user-facing
    color: MColors.eink ? MColors.background : "#000000"

    ConfigurationValue {
        id: feature
        key: "/marathon/display/foldingFeature"
        defaultValue: ""
    }

    // The phone's second panel (the Surface Duo's), null on every other.
    readonly property var companionScreen: fullScreen && typeof CompanionScreenName !== "undefined" && CompanionScreenName ? Array.from(Qt.application.screens).find(s => s.name === CompanionScreenName) ?? null : null
    readonly property Item companionHost: second.item ? second.item.contentItem : contentItem

    // The compositor turns the content item with the app in front: laid out in
    // the window's own size, a turned scene would be cut off.
    readonly property size scene: Qt.size(contentItem.width, contentItem.height)
    readonly property var layoutInfo: simulating ? FoldLayout.simulate(scene.width, scene.height, posture, hingeGap) : companionScreen ? FoldLayout.resolveScreens(Qt.size(width, height), Qt.size(companionScreen.width, companionScreen.height), scene, Qt.size(companionHost.width, companionHost.height), feature.value) : FoldLayout.resolve(scene.width, scene.height, feature.value)
    readonly property rect primaryPane: layoutInfo.primary
    readonly property rect companionPane: layoutInfo.companion
    readonly property bool companionEnabled: layoutInfo.split && SettingsManagerCpp.firstRunComplete && Display.screenOn && !SessionStore.isLocked && !SessionStore.showLockScreen && !shell.showPinScreen && !shell.promptActive && !UIStore.quickSettingsOpen && !UIStore.searchOpen

    MarathonShell {
        id: shell
        width: window.primaryPane.width
        height: window.primaryPane.height
        clip: window.layoutInfo.split && !window.companionScreen
        focus: true
    }

    // Shown and powered by the compositor, which must know the window before
    // an app's surface can be in it.
    Loader {
        id: second
        active: !!window.companionScreen
        sourceComponent: Window {
            screen: window.companionScreen
            x: window.companionScreen.virtualX
            y: window.companionScreen.virtualY
            width: window.companionScreen.width
            height: window.companionScreen.height
            flags: Qt.FramelessWindowHint
            visible: false
            color: window.color
            title: window.title
        }

        readonly property bool shown: !!item && window.companionEnabled
        onShownChanged: {
            if (shell.compositor)
                shell.compositor.setCompanionActive(shown);
        }

        Connections {
            target: WaylandCompositorManager
            function onCompositorCreated(compositor) {
                if (second.item) {
                    compositor.addCompanionWindow(second.item);
                    compositor.setCompanionActive(second.shown);
                }
            }
        }
    }

    Loader {
        id: tools
        parent: window.companionHost
        active: window.simulating
        visible: window.companionEnabled
        enabled: visible
        x: window.companionPane.x
        y: window.companionPane.y
        width: window.companionPane.width
        height: window.companionPane.height
        clip: true
        sourceComponent: DuoTools {}
    }

    CompanionWindow {
        id: companion
        parent: window.companionHost
        tasks: Tasks
        primaryId: UIStore.appWindowOpen ? UIStore.currentAppId : ""
        candidate: available ? shell.movableWindow : null
        minimizeCurrent: () => shell.handleHomeKey()
        available: window.companionEnabled && (!tools.item || tools.item.page === 0)
        visible: available
        enabled: visible
        x: window.companionPane.x
        y: window.companionPane.y + (tools.item ? tools.item.appArea.y : 0)
        width: window.companionPane.width
        height: tools.item ? tools.item.appArea.height : window.companionPane.height
        clip: true
    }

    Loader {
        parent: window.companionHost
        x: companion.x
        y: companion.y + companion.barHeight
        width: companion.width
        height: Math.max(0, companion.height - companion.barHeight)
        active: companion.available && !companion.occupied
        clip: true
        sourceComponent: CompanionLauncher {
            onLaunch: appId => {
                if (window.companionEnabled)
                    Tasks.launchApp(appId);
            }
        }
    }

    Shortcut {
        enabled: window.simulating
        sequence: "F5"
        onActivated: window.posture = "book"
    }

    Shortcut {
        enabled: window.simulating
        sequence: "F6"
        onActivated: window.posture = "tabletop"
    }

    Shortcut {
        enabled: window.simulating
        sequence: "F7"
        onActivated: window.posture = "crease"
    }

    Shortcut {
        enabled: window.simulating
        sequence: "F8"
        onActivated: window.posture = "single"
    }

    Shortcut {
        enabled: window.simulating
        sequence: "F9"
        onActivated: window.hingeGap = Math.max(0, window.hingeGap - 4)
    }

    Shortcut {
        enabled: window.simulating
        sequence: "F10"
        onActivated: window.hingeGap = Math.min(160, window.hingeGap + 4)
    }
}
