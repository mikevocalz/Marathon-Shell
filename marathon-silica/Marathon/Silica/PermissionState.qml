import QtQuick

// Access is off, so the app cannot read the source at all. requestAccess()
// runs the action, usually Permissions.requestPermission(appId, name).
StatePlaceholder {
    id: root

    signal requestAccess

    objectName: "permissionState"
    actionText: qsTr("Allow access")
    onActionTriggered: root.requestAccess()
}
