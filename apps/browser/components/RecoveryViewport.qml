import QtQuick

// The native renderer owns this scroll area. The Fabric action stays
// outside it so long error messages never push recovery off screen.
Flickable {
    required property Item message
    required property real bottomInset

    anchors.fill: parent
    anchors.bottomMargin: bottomInset
    clip: true
    contentWidth: width
    contentHeight: Math.max(height, message.height)
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.VerticalFlick
    onVisibleChanged: if (visible)
        contentY = 0
}
