import QtQuick

Rectangle {
    id: button
    property string label
    property bool primary: false
    signal clicked()
    implicitHeight: 40
    implicitWidth: Math.max(68, caption.implicitWidth + 28)
    radius: 12
    color: tap.pressed ? "#89dacf" : primary ? "#52e8c5" : "#233849"
    border.color: activeFocus ? "white" : "transparent"
    activeFocusOnTab: visible && enabled
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.onPressAction: if (enabled && visible) clicked()
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()
    Text {
        id: caption
        anchors.centerIn: parent
        text: button.label
        color: button.primary || tap.pressed ? "#06252b" : "#f2fbff"
        font.pixelSize: 16
        font.weight: Font.DemiBold
    }
    property bool useTapHandler: true
    TapHandler {
        id: tap
        enabled: button.useTapHandler
        gesturePolicy: TapHandler.WithinBounds
        onTapped: button.clicked()
    }
}
