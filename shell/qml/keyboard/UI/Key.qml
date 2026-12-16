pragma ComponentBehavior: Bound

import MarathonOS.Shell 1.0
import QtQuick
import Sailfish.Silica 1.0 as Silica

Rectangle {
    id: key

    property Item keySurface
    readonly property bool actionKey: keySurface !== null && text === "enter"
    readonly property color faceColor: actionKey ? MColors.textOnAccent : pressed || highlighted ? Silica.Theme.highlightColor : Silica.Theme.primaryColor
    property string text: ""
    property string displayText: text
    property string alternateText: ""
    property var alternateChars: []
    property bool isSpecial: false
    property string iconName: ""
    property int keyCode: Qt.Key_unknown
    property alias fontFamily: keyText.font.family
    property bool pressed: false
    property bool highlighted: false
    property bool showingAlternates: false
    property int selectedAlternate: -1
    property bool autoRepeat: false
    // Hold does something of its own, so release mustn't also click.
    property bool consumesHold: autoRepeat

    signal clicked
    signal pressAndHold
    signal released
    signal alternateSelected(string character)

    width: Math.round(60 * Constants.scaleFactor)
    height: Math.round(45 * Constants.scaleFactor)
    // The adaptive rows distinguish letter keys and actions. Other
    // layouts retain their original flat letter treatment.
    color: "transparent"

    Rectangle {
        anchors.fill: parent
        anchors.margins: Math.round(Silica.Theme.paddingSmall / 2)
        radius: key.keySurface ? Silica.Theme.paddingMedium : Silica.Theme.paddingSmall
        visible: key.pressed || key.isSpecial || key.keySurface !== null
        color: key.actionKey ? Silica.Theme.highlightColor : key.pressed ? Silica.Theme.rgba(Silica.Theme.highlightBackgroundColor, Silica.Theme.highlightBackgroundOpacity) : Silica.Theme.rgba(Silica.Theme.primaryColor, key.keySurface && !key.isSpecial ? 0.135 : 0.08)
        opacity: key.actionKey && key.pressed ? 0.7 : 1
    }

    Item {
        anchors.centerIn: parent
        width: parent.width - Math.round(12 * Constants.scaleFactor)
        height: parent.height - Math.round(8 * Constants.scaleFactor)

        GlyphIcon {
            objectName: "keyGlyph"
            visible: key.iconName !== ""
            name: key.iconName
            size: key.keySurface ? Math.min(key.width - 4, Math.round(26 * Constants.scaleFactor)) : Silica.Theme.iconSizeSmall
            color: key.faceColor
            anchors.centerIn: parent
        }

        Text {
            id: keyText

            visible: key.iconName === ""
            text: key.displayText
            color: key.faceColor
            font.family: Silica.Theme.fontFamily
            font.pixelSize: key.isSpecial ? Silica.Theme.fontSizeSmall : Silica.Theme.fontSizeLarge
            width: Math.max(1, key.width - 4)
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 10
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            anchors.centerIn: parent
        }

        Text {
            visible: key.alternateText !== "" && !key.pressed
            text: key.alternateText
            color: Silica.Theme.secondaryColor
            font.family: Silica.Theme.fontFamily
            font.pixelSize: Silica.Theme.fontSizeTiny
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Math.round(2 * Constants.scaleFactor)
        }
    }

    Rectangle {
        id: preview

        visible: key.pressed && !key.isSpecial && !key.showingAlternates
        width: Math.round(70 * Constants.scaleFactor)
        height: Math.round(80 * Constants.scaleFactor)
        x: key.keySurface ? Math.max(-alternatePopup.keyGlobalX, Math.min((parent.width - width) / 2, alternatePopup.screenWidth - alternatePopup.keyGlobalX - width)) : (parent.width - width) / 2
        y: -height - Math.round(10 * Constants.scaleFactor)
        z: 1000
        radius: Silica.Theme.paddingMedium
        color: MColors.scrim(0.9)

        Text {
            text: key.displayText
            color: Silica.Theme.highlightColor
            font.family: Silica.Theme.fontFamily
            font.pixelSize: Silica.Theme.fontSizeHuge
            anchors.centerIn: parent
        }
    }

    Loader {
        id: alternatePopup

        readonly property real padding: Math.round(Silica.Theme.paddingSmall / 2)
        readonly property real cellWidth: Math.min(key.width, Math.max(1, screenWidth - 2 * padding) / Math.max(1, key.alternateChars.length))
        property real popupWidth: key.alternateChars.length * cellWidth + 2 * padding
        property real keyGlobalX: key.pressed ? key.mapToItem(key.keySurface, 0, 0).x : 0
        property real screenWidth: key.keySurface ? key.keySurface.width : Constants.screenWidth

        active: key.showingAlternates && key.alternateChars.length > 0
        z: 2000
        x: {
            var centerX = (key.width - popupWidth) / 2;
            var leftEdge = keyGlobalX + centerX;
            var rightEdge = leftEdge + popupWidth;
            if (leftEdge < 0)
                return -keyGlobalX;
            else if (rightEdge > screenWidth)
                return screenWidth - keyGlobalX - popupWidth;
            else
                return centerX;
        }
        anchors.bottom: parent.top
        anchors.bottomMargin: Math.round(Silica.Theme.paddingSmall / 2)

        sourceComponent: Rectangle {
            width: alternatePopup.popupWidth
            height: key.height + 2 * alternatePopup.padding
            radius: Silica.Theme.paddingMedium
            color: MColors.scrim(0.9)

            Row {
                anchors.centerIn: parent

                Repeater {
                    model: key.alternateChars

                    Rectangle {
                        id: altKey

                        required property var modelData
                        required property int index
                        readonly property bool selected: index === key.selectedAlternate

                        objectName: "alternate_" + index
                        width: alternatePopup.cellWidth
                        height: key.height
                        radius: Silica.Theme.paddingSmall
                        color: selected ? Silica.Theme.rgba(Silica.Theme.highlightBackgroundColor, Silica.Theme.highlightBackgroundOpacity) : "transparent"

                        Text {
                            anchors.centerIn: parent
                            text: altKey.modelData
                            color: altKey.selected ? Silica.Theme.highlightColor : Silica.Theme.primaryColor
                            font.family: Silica.Theme.fontFamily
                            font.pixelSize: Silica.Theme.fontSizeLarge
                        }
                    }
                }
            }
        }
    }

    MouseArea {
        id: mouseArea

        property bool longPressTriggered: false
        property point holdPoint

        anchors.fill: parent
        onPressed: function (mouse) {
            key.pressed = true;
            longPressTriggered = false;
            key.selectedAlternate = -1;
            if (SettingsManagerCpp.keyboardHapticStrength !== "off")
                HapticManager.light();
            longPressTimer.restart();

            mouse.accepted = true;
        }
        // This MouseArea keeps the grab, so it drives the popup.
        onPositionChanged: function (mouse) {
            if (!key.showingAlternates)
                return;
            if (key.selectedAlternate < 0 && Math.hypot(mouse.x - holdPoint.x, mouse.y - holdPoint.y) < Silica.Theme.startDragDistance)
                return;
            var i = Math.floor((mouse.x - alternatePopup.x - alternatePopup.padding) / alternatePopup.cellWidth);
            key.selectedAlternate = Math.max(0, Math.min(key.alternateChars.length - 1, i));
        }
        onReleased: function (mouse) {
            longPressTimer.stop();
            repeatTimer.stop();
            key.pressed = false;
            if (key.showingAlternates) {
                if (key.selectedAlternate >= 0)
                    key.alternateSelected(key.alternateChars[key.selectedAlternate]);
                else
                    key.clicked();
            } else if (!(longPressTriggered && key.consumesHold) && containsMouse) {
                key.clicked();
            }
            key.showingAlternates = false;
            key.selectedAlternate = -1;
            key.released();
            mouse.accepted = true;
        }
        onCanceled: {
            longPressTimer.stop();
            repeatTimer.stop();
            key.pressed = false;
            key.showingAlternates = false;
            key.selectedAlternate = -1;
        }
    }

    Timer {
        id: longPressTimer

        interval: 500
        repeat: false
        onTriggered: {
            mouseArea.longPressTriggered = true;
            if (key.alternateChars.length > 0) {
                if (SettingsManagerCpp.keyboardHapticStrength !== "off")
                    HapticManager.medium();
                mouseArea.holdPoint = Qt.point(mouseArea.mouseX, mouseArea.mouseY);
                key.showingAlternates = true;
            }
            key.pressAndHold();
            if (key.autoRepeat) {
                key.clicked();
                repeatTimer.start();
            }
        }
    }

    Timer {
        id: repeatTimer

        interval: 80
        repeat: true
        onTriggered: key.clicked()
    }

    Behavior on color {
        ColorAnimation {
            duration: 50
            easing.type: Easing.Linear
        }
    }

    Behavior on scale {
        NumberAnimation {
            duration: 50
            easing.type: Easing.OutCubic
        }
    }
}
