pragma ComponentBehavior: Bound

import "../keyboard/Core"
import MarathonOS.Shell 1.0
import QtQuick

// Loads MarathonKeyboard asynchronously at startup; loading it on first focus
// lost the first tap on slow devices.
Item {
    id: keyboardContainer

    property bool active: false
    property bool rabbit: false
    property bool wheelEnabled: false
    property rect pane
    property point flatFold
    property real primaryWidth: width
    readonly property bool tabletop: pane.y > 0
    readonly property bool book: pane.x > 0
    readonly property real availableHeight: Math.max(1, (tabletop ? pane.height : parent ? parent.height : 0) - Constants.navBarHeight)
    readonly property real panelHeight: Math.min(availableHeight, keyboardHeight)
    readonly property real keyboardHeight: marathonKeyboardLoader.item ? (marathonKeyboardLoader.item as MarathonKeyboard).implicitHeight : 0
    // 0 down, 1 up; the keys slide, the panel keeps its size.
    property real shown: active ? 1 : 0
    // The app area given up to the keyboard: taken once it is fully up and
    // handed back as it starts down, so apps resize once, not every frame.
    readonly property real reservedHeight: active && shown === 1 && !tabletop ? panelHeight : 0

    width: parent ? parent.width : 0
    height: panelHeight
    anchors.left: parent.left
    anchors.right: parent.right
    anchors.bottom: parent.bottom
    anchors.bottomMargin: Constants.navBarHeight
    z: Constants.zIndexKeyboard
    visible: shown > 0
    clip: shown < 1
    // The keys stay up until they have slid out.
    onShownChanged: {
        if (shown === 0 && !active && marathonKeyboardLoader.item)
            (marathonKeyboardLoader.item as MarathonKeyboard).hide();
    }
    onActiveChanged: {
        Logger.info("VirtualKeyboard", "Container active set to: " + active);
        if (active && marathonKeyboardLoader.item)
            (marathonKeyboardLoader.item as MarathonKeyboard).show();
        // Apps read the panel's visibility from the input context.
        // qmllint disable missing-property
        if (active && !Qt.inputMethod.visible)
            Qt.inputMethod.show();
        else if (!active && Qt.inputMethod.visible)
            Qt.inputMethod.hide();
        // qmllint enable missing-property
    }

    function refreshFieldHints() {
        if (marathonKeyboardLoader.item)
            (marathonKeyboardLoader.item as MarathonKeyboard).refreshFieldHints();
    }

    // On the R1, clockwise rotation puts the wheel under the field.
    // Reuse native cursor dispatch so clients receive ordinary arrow keys.
    Shortcut {
        enabled: keyboardContainer.wheelEnabled && marathonKeyboardLoader.item !== null
        sequence: "Up"
        onActivated: (marathonKeyboardLoader.item as MarathonKeyboard).inputContext.sendCursorKey(Qt.Key_Left)
    }
    Shortcut {
        enabled: keyboardContainer.wheelEnabled && marathonKeyboardLoader.item !== null
        sequence: "Down"
        onActivated: (marathonKeyboardLoader.item as MarathonKeyboard).inputContext.sendCursorKey(Qt.Key_Right)
    }

    Loader {
        id: marathonKeyboardLoader

        width: parent.width
        height: keyboardContainer.keyboardHeight
        y: (1 - keyboardContainer.shown) * keyboardContainer.panelHeight
        transform: Scale {
            yScale: keyboardContainer.keyboardHeight > 0 ? keyboardContainer.panelHeight / keyboardContainer.keyboardHeight : 1
        }
        active: true
        asynchronous: true

        sourceComponent: MarathonKeyboard {
            compactKeys: keyboardContainer.rabbit
            foldPoint: keyboardContainer.tabletop ? Qt.point(0, keyboardContainer.pane.y) : keyboardContainer.flatFold
            leftEdge: keyboardContainer.book ? keyboardContainer.primaryWidth : 0
            rightEdge: keyboardContainer.pane.x
            onDismissRequested: {
                if (SettingsManagerCpp.keyboardHapticStrength !== "off")
                    HapticManager.light();
                keyboardContainer.active = false;
                Logger.info("VirtualKeyboard", "Keyboard dismissed via dismiss button");
            }
            Component.onCompleted: {
                Logger.info("VirtualKeyboard", "MarathonKeyboard created");
                if (keyboardContainer.active)
                    show();
            }
        }
    }

    Behavior on shown {
        NumberAnimation {
            duration: keyboardContainer.rabbit || keyboardContainer.book || keyboardContainer.tabletop ? 0 : MMotion.dur(MMotion.normal)
            easing.type: Easing.Bezier
            easing.bezierCurve: MMotion.easingDecelerateCurve
        }
    }
}
