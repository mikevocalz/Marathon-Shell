import QtQuick
import "../../shell/qml/ui/PhosphorGlyphs.js" as Icons

ListView {
    id: feed
    required property string iconFont
    signal chosen(var entry)
    clip: true
    currentIndex: -1
    boundsBehavior: Flickable.StopAtBounds
    onMovementStarted: currentIndex = -1
    onModelChanged: currentIndex = -1
    function step(d) {
        if (!count || !enabled || !visible)
            return;
        if (!d) {
            if (currentIndex >= 0 && currentIndex < count)
                chosen(model[currentIndex]);
            return;
        }
        currentIndex = Math.max(0, Math.min(count - 1, currentIndex < 0 ? 0 : currentIndex + d));
        positionViewAtIndex(currentIndex, ListView.Contain);
    }
    delegate: Rectangle {
        id: row
        required property int index
        required property var modelData
        width: feed.width
        height: R1Theme.constants.touchTargetSmall
        radius: R1Theme.radius.xl
        color: tap.pressed || feed.currentIndex === index ? R1Theme.colors.tealHalo : "transparent"
        Behavior on color {
            enabled: !R1Theme.motion.reduceMotion
            ColorAnimation {
                duration: R1Theme.motion.fast
            }
        }
        Accessible.role: Accessible.ListItem
        Accessible.selected: feed.currentIndex === index
        Accessible.name: [modelData.title, modelData.info, modelData.unread ? qsTr("Unread") : ""].join(" ")
        Accessible.onPressAction: feed.chosen(modelData)
        Rectangle {
            id: disc
            width: R1Theme.constants.iconSizeLarge
            height: width
            radius: width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: R1Theme.colors.selectionWash
            Text {
                anchors.centerIn: parent
                text: Icons.Glyphs[row.modelData.icon] || ""
                font.family: feed.iconFont
                font.pixelSize: R1Theme.constants.iconSizeSmall
                color: R1Theme.colors.accent
            }
            Rectangle {
                visible: !!row.modelData.unread
                anchors.right: parent.right
                width: 10
                height: 10
                radius: 5
                color: R1Theme.colors.accent
            }
        }
        Column {
            anchors.left: disc.right
            anchors.leftMargin: R1Theme.spacing.md
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            Text {
                width: parent.width
                text: row.modelData.title
                textFormat: Text.PlainText
                font.family: R1Theme.typography.bodyFace
                font.pixelSize: R1Theme.typography.sizeHeadline
                font.weight: Font.DemiBold
                color: R1Theme.colors.textPrimary
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                text: row.modelData.info
                textFormat: Text.PlainText
                font.family: R1Theme.typography.bodyFace
                font.pixelSize: R1Theme.typography.sizeFootnote
                color: R1Theme.colors.textSecondary
                elide: Text.ElideRight
            }
        }
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            width: parent.width - disc.width - R1Theme.spacing.md
            height: 1
            color: R1Theme.colors.borderGlass
        }
        TapHandler {
            id: tap
            onTapped: feed.chosen(row.modelData)
        }
    }
}
