import QtQuick
import MarathonOS.Shell
import Sailfish.Silica 1.0 as Silica

// Quick Settings switch: a glass key lit with the ambience highlight when
// on, its label beneath. Sized from Silica's units, so it grows with
// the density and the user's interface size.
Item {
    id: tile

    property string iconName: "square"
    property string label: ""
    property bool on: false
    // One-shot actions (Screenshot, Power) are buttons, not switches.
    property bool checkable: true
    // The backend is switching: pulse the ring as Silica's Switch.busy does.
    property bool busy: false

    signal toggled
    signal held

    implicitWidth: Silica.Theme.itemSizeExtraLarge
    implicitHeight: circle.height + Silica.Theme.paddingSmall + labelText.height

    activeFocusOnTab: true
    Keys.onReturnPressed: event => {
        if (!event.isAutoRepeat)
            tile.toggled();
    }
    Keys.onSpacePressed: event => {
        if (!event.isAutoRepeat)
            tile.toggled();
    }
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.checkable: checkable
    Accessible.checked: checkable && on
    Accessible.onPressAction: toggled()

    Rectangle {
        id: circle

        objectName: "ring"
        anchors.horizontalCenter: parent.horizontalCenter
        width: Silica.Theme.itemSizeSmall
        height: width
        radius: MRadius.xl
        scale: tileMouse.pressed && !MMotion.reduceMotion ? 0.96 : 1.0
        // The lower edge also identifies an enabled switch without color.
        color: tile.on ? Silica.Theme.rgba(Silica.Theme.highlightBackgroundColor, Silica.Theme.highlightBackgroundOpacity) : Silica.Theme.rgba(Silica.Theme.primaryColor, tileMouse.pressed ? 0.16 : 0.06)
        border.width: tile.activeFocus ? Math.max(2, Silica.Theme.pixelRatio * 2) : Math.max(1, Math.round(Silica.Theme.paddingSmall / 4))
        border.color: tile.activeFocus ? MColors.textPrimary : tile.busy ? Silica.Theme.rgba(Silica.Theme.highlightColor, busyPulse.bright ? 1 : Silica.Theme.opacityLow) : tile.on ? Silica.Theme.highlightColor : MColors.quietEdge

        Behavior on border.color {
            enabled: tile.busy && !MMotion.reduceMotion
            ColorAnimation {
                duration: busyPulse.interval - 50
                easing.type: Easing.InOutQuad
            }
        }
        Behavior on color {
            enabled: !MMotion.reduceMotion
            ColorAnimation {
                duration: MMotion.quick
            }
        }
        Behavior on scale {
            enabled: !MMotion.reduceMotion
            NumberAnimation {
                duration: MMotion.quick
                easing.type: Easing.OutQuad
            }
        }

        Rectangle {
            visible: tile.on
            width: parent.width / 3
            height: Math.max(2, Silica.Theme.pixelRatio * 2)
            color: Silica.Theme.highlightColor
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
        }
        GlyphIcon {
            anchors.centerIn: parent
            name: tile.iconName
            size: Silica.Theme.iconSizeSmall
            color: tile.on || tileMouse.pressed ? Silica.Theme.highlightColor : Silica.Theme.primaryColor
        }
    }

    Text {
        id: labelText

        anchors.top: circle.bottom
        anchors.topMargin: Silica.Theme.paddingSmall
        anchors.horizontalCenter: parent.horizontalCenter
        width: tile.width
        text: tile.label
        textFormat: Text.PlainText
        font.weight: tile.on ? MTypography.weightDemiBold : MTypography.weightNormal
        color: tile.on ? Silica.Theme.highlightColor : Silica.Theme.secondaryColor
        font.family: Silica.Theme.fontFamily
        font.pixelSize: Silica.Theme.fontSizeTiny
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
    }

    Timer {
        id: busyPulse

        property bool bright: true

        objectName: "busyPulse"
        interval: 500
        repeat: true
        running: tile.busy && tile.visible && !MMotion.reduceMotion
        onRunningChanged: bright = true
        onTriggered: bright = !bright
    }

    MouseArea {
        id: tileMouse

        anchors.fill: parent
        onClicked: tile.toggled()
        onPressAndHold: tile.held()
    }
}
