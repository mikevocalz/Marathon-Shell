pragma ComponentBehavior: Bound

import MarathonOS.Shell
import QtQuick
import Sailfish.Silica 1.0 as Silica

Rectangle {
    id: panel

    signal launch(string appId)

    color: MColors.background

    FilteredAppModel {
        id: apps
    }

    GridView {
        id: grid

        anchors.fill: parent
        anchors.margins: Silica.Theme.paddingLarge
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cellWidth: width / Math.max(1, Math.floor(width / (Silica.Theme.iconSizeLauncher * 1.6)))
        cellHeight: Silica.Theme.iconSizeLauncher + 2 * Silica.Theme.fontSizeTiny + Silica.Theme.paddingLarge
        model: apps.filteredApps
        delegate: Rectangle {
            id: tile

            required property var modelData

            function open() {
                if (modelData && modelData.id)
                    panel.launch(modelData.id);
            }

            width: grid.cellWidth
            height: grid.cellHeight
            radius: Silica.Theme.paddingLarge
            color: tap.pressed || activeFocus ? Silica.Theme.rgba(Silica.Theme.highlightColor, 0.2) : "transparent"
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: modelData.name
            Accessible.onPressAction: open()
            Keys.onReturnPressed: open()
            Keys.onSpacePressed: open()

            TapHandler {
                id: tap
                onTapped: tile.open()
            }
            MAppIcon {
                id: icon
                anchors.horizontalCenter: parent.horizontalCenter
                y: Silica.Theme.paddingMedium
                source: tile.modelData.icon || ""
                size: Silica.Theme.iconSizeLauncher
            }
            Text {
                anchors.top: icon.bottom
                anchors.topMargin: Silica.Theme.paddingSmall
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: tile.modelData.name
                color: Silica.Theme.primaryColor
                font.family: Silica.Theme.fontFamily
                font.pixelSize: Silica.Theme.fontSizeTiny
            }
        }
    }
}
