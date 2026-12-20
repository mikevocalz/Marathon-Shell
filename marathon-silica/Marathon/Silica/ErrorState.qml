import QtQuick

// The source did not answer: "Couldn't load your messages". Say what was
// kept and how to recover in hintText; retry() runs the action.
StatePlaceholder {
    id: root

    signal retry

    objectName: "errorState"
    actionText: qsTr("Try again")
    onActionTriggered: root.retry()
}
