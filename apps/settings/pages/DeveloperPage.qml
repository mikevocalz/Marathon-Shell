pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0

Page {
    id: root

    readonly property real rowSpace: Theme.iconSizeMedium + 2 * Theme.horizontalPageMargin + Theme.paddingLarge
    readonly property bool compact: groups.width / groups.columns < rowSpace + 10 * Theme.fontSizeMedium
    readonly property bool showGroups: !compact || groups.columns > 1
    readonly property string sshLabel: !sshAvailable ? qsTr("No SSH") : Security.remoteConnection === "on" ? qsTr("SSH on") : qsTr("SSH off")
    readonly property bool sshAvailable: Security.remoteConnection === "on" || Security.remoteConnection === "off"

    objectName: "developerPage"

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge

        Column {
            id: content

            width: parent.width

            PageHeader {
                title: root.width < 12 * Theme.fontSizeMedium ? qsTr("Developer") : qsTr("Developer tools")
            }

            // Reflow the same controls so a resize preserves keyboard focus.
            Grid {
                id: groups

                readonly property bool landscape: root.width > root.height && root.height < 20 * Theme.fontSizeMedium

                width: parent.width
                columns: width >= 2 * (root.rowSpace + (landscape ? 4 : 12) * Theme.fontSizeMedium) ? 2 : 1

                Column {
                    width: groups.width / groups.columns

                    SectionHeader {
                        visible: root.showGroups
                        text: qsTr("Development")
                    }
                    SummaryListItem {
                        objectName: "developerAccess"
                        text: root.compact ? root.sshLabel : qsTr("Remote connection")
                        description: root.compact ? "" : !root.sshAvailable ? qsTr("SSH is unavailable on this system") : Security.remoteConnection === "on" ? qsTr("SSH is on · View connection details") : qsTr("SSH is off · Connect over USB or Wi-Fi")
                        iconSource: "image://theme/icon-m-computer"
                        enabled: root.sshAvailable
                        opacity: enabled ? 1 : Theme.opacityHigh
                        onClicked: if (enabled)
                            pageStack.push(Qt.resolvedUrl("DeveloperAccessPage.qml"))
                    }
                    SummaryListItem {
                        objectName: "developerRuntime"
                        text: root.compact ? qsTr("Bridge") : qsTr("Runtime & recovery")
                        description: root.compact ? "" : qsTr("Apps, debugging and software updates")
                        iconSource: "image://theme/icon-m-terminal"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperRuntimePage.qml"))
                    }
                }

                Column {
                    width: groups.width / groups.columns

                    SectionHeader {
                        visible: root.showGroups
                        text: qsTr("Diagnostics")
                    }
                    SummaryListItem {
                        objectName: "developerInput"
                        text: root.compact ? qsTr("Input") : qsTr("Input & camera")
                        description: root.compact ? "" : qsTr("Touch, wheel, keys and camera preview")
                        iconSource: "image://theme/icon-m-gesture"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperInputPage.qml"))
                    }
                    SummaryListItem {
                        objectName: "developerPerformance"
                        text: root.compact ? qsTr("Metrics") : qsTr("Performance")
                        description: root.compact ? "" : qsTr("CPU, memory, graphics and frame timing")
                        iconSource: "image://theme/icon-m-health"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperPerformancePage.qml"))
                    }
                    SummaryListItem {
                        objectName: "developerLogs"
                        text: qsTr("Logs")
                        description: root.compact ? "" : qsTr("Session events and live system logs")
                        iconSource: "image://theme/icon-m-file-note"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperLogPage.qml"))
                    }
                }
            }
        }

        VerticalScrollDecorator {}
    }
}
