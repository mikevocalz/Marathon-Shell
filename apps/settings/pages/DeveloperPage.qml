pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0

Page {
    id: root

    readonly property bool sshAvailable: Security.remoteConnection === "on" || Security.remoteConnection === "off"

    objectName: "developerPage"

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge

        Column {
            id: content

            width: parent.width

            PageHeader {
                title: qsTr("Developer tools")
            }

            // Reflow the same controls so a resize preserves keyboard focus.
            Grid {
                id: groups

                width: parent.width
                columns: width >= 2 * (Theme.iconSizeMedium + 2 * Theme.horizontalPageMargin + Theme.paddingLarge + 14 * Theme.fontSizeMedium) ? 2 : 1

                Column {
                    width: groups.width / groups.columns

                    SectionHeader {
                        text: qsTr("Development")
                    }
                    SummaryListItem {
                        objectName: "developerAccess"
                        text: qsTr("Remote connection")
                        description: !root.sshAvailable ? qsTr("SSH is unavailable on this system") : Security.remoteConnection === "on" ? qsTr("SSH is on · View connection details") : qsTr("SSH is off · Connect over USB or Wi-Fi")
                        iconSource: "image://theme/icon-m-computer"
                        enabled: root.sshAvailable
                        opacity: enabled ? 1 : Theme.opacityHigh
                        onClicked: if (enabled)
                            pageStack.push(Qt.resolvedUrl("DeveloperAccessPage.qml"))
                    }
                    SummaryListItem {
                        objectName: "developerRuntime"
                        text: qsTr("Runtime & recovery")
                        description: qsTr("Apps, debugging and software updates")
                        iconSource: "image://theme/icon-m-terminal"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperRuntimePage.qml"))
                    }
                }

                Column {
                    width: groups.width / groups.columns

                    SectionHeader {
                        text: qsTr("Diagnostics")
                    }
                    SummaryListItem {
                        objectName: "developerInput"
                        text: qsTr("Input & camera")
                        description: qsTr("Test touch, wheel and arrow keys, or open Camera")
                        iconSource: "image://theme/icon-m-gesture"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperInputPage.qml"))
                    }
                    SummaryListItem {
                        objectName: "developerPerformance"
                        text: qsTr("Performance")
                        description: qsTr("CPU, memory, graphics and frame timing")
                        iconSource: "image://theme/icon-m-display"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperPerformancePage.qml"))
                    }
                    SummaryListItem {
                        objectName: "developerLogs"
                        text: qsTr("Logs")
                        description: qsTr("Inspect this session or stream logs to a computer")
                        iconSource: "image://theme/icon-m-about"
                        onClicked: pageStack.push(Qt.resolvedUrl("DeveloperLogPage.qml"))
                    }
                }
            }
        }

        VerticalScrollDecorator {}
    }
}
