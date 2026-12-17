pragma ComponentBehavior: Bound

import MarathonOS.Shell
import QtQuick
import Sailfish.Silica 1.0 as Silica

Rectangle {
    id: panel

    signal launch(string appId)

    color: MColors.night
    MLightField {
        anchors.fill: parent
        ground: MColors.night
        accent: MColors.accent
    }
    Text {
        id: heading
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: Silica.Theme.paddingLarge
        width: Math.max(0, panel.width - 2 * Silica.Theme.paddingLarge)
        text: qsTr("Apps")
        font.family: MTypography.fontFamily
        font.pixelSize: MTypography.sizeTitle3
        font.weight: MTypography.weightDemiBold
        color: MColors.textPrimary
        Accessible.role: Accessible.Heading
        elide: Text.ElideRight
    }

    FilteredAppModel {
        id: apps
    }

    GridView {
        id: grid

        anchors.top: heading.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Silica.Theme.paddingMedium
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cellWidth: width / Math.max(1, Math.floor(width / (Silica.Theme.iconSizeLauncher * 1.6)))
        cellHeight: Silica.Theme.iconSizeLauncher + 2 * Silica.Theme.fontSizeTiny + Silica.Theme.paddingLarge
        model: apps.filteredApps
        delegate: Item {
            id: tile

            required property var modelData

            function open() {
                if (modelData && modelData.id)
                    panel.launch(modelData.id);
            }

            width: grid.cellWidth
            height: grid.cellHeight
            MFocusPlate {
                anchors.fill: parent
                anchors.margins: Silica.Theme.paddingSmall
                corner: MRadius.squircle
                stroke: Math.max(1, Silica.Theme.pixelRatio)
                accent: MColors.accent
                visible: tile.activeFocus || tap.pressed
            }
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: modelData ? modelData.name : ""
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
                source: tile.modelData ? tile.modelData.icon : ""
                size: Silica.Theme.iconSizeLauncher
            }
            Text {
                anchors.top: icon.bottom
                anchors.topMargin: Silica.Theme.paddingSmall
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: tile.modelData ? tile.modelData.name : ""
                font.weight: MTypography.weightDemiBold
                style: Text.Outline
                styleColor: MColors.inkGlass
                color: Silica.Theme.primaryColor
                font.family: Silica.Theme.fontFamily
                font.pixelSize: Silica.Theme.fontSizeTiny
            }
        }
    }
}
