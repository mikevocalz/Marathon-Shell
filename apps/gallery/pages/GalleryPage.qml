pragma ComponentBehavior: Bound

import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import "../GalleryModel.js" as Model

Page {
    id: root

    property var store

    function open(row) {
        const props = {
            store: root.store,
            kind: row.kind,
            title: rowTitle(row)
        };
        if (row.kind === "album")
            props.albumId = row.albumId;
        else if (row.kind === "memory")
            props.memoryYears = row.years;
        pageStack.push(Qt.resolvedUrl("PhotoGridPage.qml"), props);
    }

    function rowTitle(row) {
        if (row.kind === "all")
            return row.videoCount > 0 ? qsTr("Photos & videos") : qsTr("Photos");
        if (row.kind === "videos")
            return qsTr("Videos");
        if (row.kind === "memory")
            return row.years === 1 ? qsTr("A year ago") : qsTr("%1 years ago").arg(row.years);
        return row.name;
    }

    function rowDetail(row) {
        return Model.countText(row.count, row.videoCount || 0);
    }

    SilicaListView {
        id: list

        objectName: "collections"
        anchors.fill: parent
        model: Model.collections(root.store.photos, root.store.videos, root.store.albums, root.store.memories)
        header: PageHeader {
            title: qsTr("Gallery")
        }
        section.property: "section"
        section.delegate: SectionHeader {
            required property string section

            text: section === "memories" ? qsTr("Memories") : section === "albums" ? qsTr("Albums") : ""
            // Not by visible: the view shows each section item it reuses.
            height: text !== "" ? implicitHeight : 0
        }

        delegate: ListItem {
            id: row

            required property var modelData

            contentHeight: Math.max(Theme.itemSizeLarge, labels.height + 2 * Theme.paddingMedium)
            enabled: modelData.count > 0 || modelData.videoCount > 0
            Accessible.name: root.rowTitle(modelData) + ", " + root.rowDetail(modelData)
            onClicked: root.open(modelData)

            Image {
                id: thumb

                x: Theme.horizontalPageMargin
                width: Theme.itemSizeMedium
                height: width
                anchors.verticalCenter: parent.verticalCenter
                source: row.modelData.cover ? (row.modelData.cover.thumbnailPath || row.modelData.cover.path) : ""
                sourceSize.width: width
                sourceSize.height: height
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                clip: true

                Icon {
                    anchors.centerIn: parent
                    visible: !row.modelData.cover
                    source: row.modelData.kind === "videos" ? "image://theme/icon-l-video" : "image://theme/icon-l-image"
                    highlighted: row.highlighted
                }
            }

            Column {
                id: labels

                anchors {
                    left: thumb.right
                    leftMargin: Theme.paddingLarge
                    right: parent.right
                    rightMargin: Theme.horizontalPageMargin
                    verticalCenter: parent.verticalCenter
                }
                spacing: Theme.paddingSmall

                Label {
                    objectName: "collectionTitle"
                    width: parent.width
                    text: root.rowTitle(row.modelData)
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: row.highlighted ? Theme.highlightColor : Theme.primaryColor
                }
                Label {
                    objectName: "rowCount"
                    width: parent.width
                    text: root.rowDetail(row.modelData)
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: row.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                }
            }
        }

        BusyLabel {
            objectName: "busyLabel"
            running: root.store.scanning && list.count === 0
            text: qsTr("Looking for photos")
        }

        PermissionState {
            objectName: "storagePermission"
            enabled: list.count === 0 && !root.store.scanning && !root.store.storageAllowed
            text: qsTr("Gallery can't see your photos")
            hintText: qsTr("Allow Storage access in Settings › Apps.")
            actionText: qsTr("Open Settings")
            onRequestAccess: root.store.openAccessSettings()
        }

        ErrorState {
            objectName: "libraryError"
            enabled: list.count === 0 && !root.store.scanning && root.store.storageAllowed && root.store.libraryFailed
            text: qsTr("Couldn't read your photos")
            hintText: qsTr("Your files weren't changed. Close Gallery and open it again.")
            actionText: ""
        }

        EmptyState {
            objectName: "placeholder"
            enabled: list.count === 0 && !root.store.scanning && root.store.storageAllowed && !root.store.libraryFailed
            text: qsTr("No photos yet")
            hintText: qsTr("Take photos with Camera, or copy images into your Pictures folder")
        }

        VerticalScrollDecorator {}
    }
}
