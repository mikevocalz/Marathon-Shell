import MarathonOS.Shell
import QtQuick
import Sailfish.Silica 1.0 as Silica

Rectangle {
    id: badge

    required property int count
    readonly property string displayCount: count > 99 ? "99+" : String(count)

    visible: count > 0
    implicitHeight: digits.implicitHeight + Silica.Theme.paddingSmall
    implicitWidth: Math.max(implicitHeight, digits.implicitWidth + 2 * Silica.Theme.paddingSmall)
    radius: height / 2
    color: Silica.Theme.rgba(Silica.Theme.highlightColor, 0.16)
    Accessible.ignored: true // The owning filter announces the exact count.

    Text {
        id: digits

        anchors.centerIn: parent
        text: badge.displayCount
        font.family: MTypography.monoFamily
        font.pixelSize: Silica.Theme.fontSizeExtraSmall
        font.bold: true
        color: Silica.Theme.highlightColor
    }
}
