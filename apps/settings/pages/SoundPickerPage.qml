pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0

Page {
    id: page

    // "ringtone", "notification" or "alarm".
    property string soundType: "ringtone"
    readonly property string key: ({
            ringtone: "ringtone",
            notification: "notificationSound",
            alarm: "alarmSound"
        })[soundType]
    readonly property string current: Settings[key]
    readonly property string title: ({
            ringtone: qsTr("Ringtone"),
            notification: qsTr("Notification sound"),
            alarm: qsTr("Alarm sound")
        })[soundType]

    // Read once; Try again reads the list again.
    property var sounds: load()

    function load() {
        return soundType === "notification" ? Settings.availableNotificationSounds() : soundType === "alarm" ? Settings.availableAlarmSounds() : Settings.availableRingtones();
    }

    function choose(path) {
        Settings[key] = path;
        Audio.previewSound(path);
    }

    SilicaListView {
        id: view

        objectName: "soundList"
        anchors.fill: parent
        model: page.sounds
        header: PageHeader {
            title: page.title
            description: qsTr("Tap a sound to choose and hear it")
        }

        delegate: ListItem {
            id: item

            required property string modelData
            readonly property bool selected: modelData === page.current
            readonly property string name: Settings.formatSoundName(modelData)

            objectName: "sound-" + name
            Accessible.role: Accessible.RadioButton
            Accessible.name: name
            Accessible.checked: selected
            onClicked: page.choose(modelData)

            Label {
                anchors {
                    left: parent.left
                    leftMargin: Theme.horizontalPageMargin
                    right: check.left
                    rightMargin: Theme.paddingMedium
                    verticalCenter: parent.verticalCenter
                }
                text: item.name
                truncationMode: TruncationMode.Fade
                color: item.selected || item.highlighted ? Theme.highlightColor : Theme.primaryColor
            }
            Icon {
                id: check

                anchors {
                    right: parent.right
                    rightMargin: Theme.horizontalPageMargin
                    verticalCenter: parent.verticalCenter
                }
                visible: item.selected
                source: "image://theme/icon-s-accept"
                color: Theme.highlightColor
            }
        }

        ErrorState {
            objectName: "soundsError"
            enabled: view.count === 0 && Settings.soundsFailed
            text: qsTr("Couldn't list sounds")
            onRetry: page.sounds = page.load()
        }

        EmptyState {
            objectName: "soundsPlaceholder"
            enabled: view.count === 0 && !Settings.soundsFailed
            text: qsTr("No sounds installed")
        }

        VerticalScrollDecorator {}
    }
}
