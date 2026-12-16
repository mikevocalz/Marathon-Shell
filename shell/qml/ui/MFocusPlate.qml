import QtQuick

Rectangle {
    id: plate
    required property color accent
    required property real corner
    required property real stroke
    radius: Math.min(corner, height / 4, width / 4)
    border.color: accent
    border.width: stroke
    gradient: Gradient {
        GradientStop {
            position: 0
            color: Qt.rgba(plate.accent.r, plate.accent.g, plate.accent.b, 0.24)
        }
        GradientStop {
            position: 1
            color: Qt.rgba(plate.accent.r, plate.accent.g, plate.accent.b, 0.07)
        }
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: parent.width / 4
        height: plate.stroke * 2
        color: plate.accent
    }
}
