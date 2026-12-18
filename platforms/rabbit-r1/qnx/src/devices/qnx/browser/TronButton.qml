import QtQuick
import "Tron.js" as Theme

Rectangle {
    id: button
    required property string label
    property bool primary: false
    signal clicked()
    implicitHeight: 48
    radius: Theme.controlRadius
    color: primary ? "#60f7df" : Qt.styleHints.colorScheme === Qt.ColorScheme.Light ? "#d6e8e6" : Theme.surfaceRaised
    border.color: activeFocus ? Theme.focus : Theme.border
    border.width: activeFocus ? 2 : Theme.borderWidth
    opacity: !enabled ? 0.47 : area.pressed ? 0.8 : 1
    activeFocusOnTab: enabled && visible
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.onPressAction: if (enabled) clicked()
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()
    Text {
        anchors.centerIn: parent
        color: button.primary || Qt.styleHints.colorScheme === Qt.ColorScheme.Light ? "#092f34" : Theme.text
        font.pixelSize: 19; font.weight: Font.DemiBold
        width: parent.width-8; horizontalAlignment: Text.AlignHCenter
        text: button.label; textFormat: Text.PlainText; elide: Text.ElideRight
    }
    MouseArea { id: area; anchors.fill: parent; onClicked: button.clicked() }
}
