pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0
import MarathonOS.Settings 1.0

Page {
    id: page

    objectName: "developerRuntimePage"
    property int initialWorkflow: 0
    readonly property bool remoteOn: Security.remoteConnection === "on"
    readonly property bool canConfigure: remoteOn || Security.remoteConnection === "off"
    readonly property bool momentics: workflow.currentIndex === 4
    readonly property string user: Security.currentUsername()
    property var addresses: []
    readonly property string host: addresses[connection.currentIndex]?.address || ""
    readonly property string target: momentics ? qnxTarget.text.trim() : remoteOn && host ? user + "@" + host : ""
    readonly property bool validTarget: !target.startsWith("root@") && /^[a-z_][a-z0-9_-]{0,31}@(?:[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?(?:[.][a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?)*|[a-fA-F0-9]*:[a-fA-F0-9:]+(?:%[a-zA-Z0-9_.-]+)?)$/.test(target)
    readonly property var operations: ["metro", "logs", "install example.marathon", "recovery", "momentics", "diagnostics", "metro --inspect"]
    readonly property string command: validTarget && operations[workflow.currentIndex] ? "python3 tools/mdb/mdb.py " + target + " " + operations[workflow.currentIndex] : ""

    function refresh() {
        const previous = host;
        const next = remoteOn ? Array.from(SettingsController.remoteAddresses()) : [];
        if (JSON.stringify(next) === JSON.stringify(addresses))
            return;
        addresses = next;
        connection.currentIndex = Math.max(0, next.findIndex(a => a.address === previous));
    }

    function updateSummary() {
        switch (Updates.state) {
        case "unsupported":
            return qsTr("Over-the-air updates unavailable");
        case "rolledBack":
            return qsTr("Restored %1 after %2 failed to start").arg(Updates.osVersion).arg(Updates.rolledBackVersion);
        case "readyToReboot":
            return qsTr("Ready to restart into %1").arg(Updates.availableVersion);
        case "available":
            return qsTr("Version %1 available").arg(Updates.availableVersion);
        case "downloading":
            return qsTr("Downloading %1").arg(Updates.availableVersion);
        case "error":
            return qsTr("Update failed · Review details");
        default:
            return Updates.osVersion ? qsTr("Marathon OS %1").arg(Updates.osVersion) : qsTr("View update status");
        }
    }

    function instructions() {
        switch (workflow.currentIndex) {
        case 0:
            return qsTr("Start Metro on your computer and keep the tunnel open. Point a React Native development build at 127.0.0.1:8081. Save an edit to test Fast Refresh. Press j in Metro for supported DevTools sessions.");
        case 1:
            return qsTr("Follow live logs on your computer. Press Ctrl+C to stop. Remove personal information before sharing.");
        case 2:
            return qsTr("On a developer image with marathon-dev, choose a signed package. Replace example.marathon with its path on your computer. Keep its .minisig file beside it.");
        case 3:
            return qsTr("Inspect recovery metadata without changing the boot slot. Supported devices restore the previous version automatically if an update fails to start.");
        case 4:
            return qsTr("Load the QNX SDP environment on your computer. Check qconn on a separate QNX target before attaching in Momentics.");
        case 5:
            return qsTr("Check the wheel, video devices and R1 motor driver. This check leaves the camera in place.");
        case 6:
            return qsTr("List the number of inspector targets on your computer’s Metro server. This includes all connected devices.");
        default:
            return "";
        }
    }

    onStatusChanged: if (status === PageStatus.Active)
        refresh()
    onRemoteOnChanged: if (status === PageStatus.Active)
        refresh()

    Timer {
        running: page.status === PageStatus.Active && page.remoteOn && !page.momentics
        interval: 5000
        repeat: true
        onTriggered: page.refresh()
    }

    component Hint: Label {
        x: Theme.horizontalPageMargin
        width: parent.width - 2 * Theme.horizontalPageMargin
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        font.pixelSize: Theme.fontSizeSmall
        color: Theme.secondaryHighlightColor
        bottomPadding: Theme.paddingMedium
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge

        Column {
            id: content

            width: parent.width

            PageHeader {
                title: qsTr("Runtime & recovery")
            }
            Grid {
                id: groups

                width: parent.width
                columns: width >= 2 * (2 * Theme.horizontalPageMargin + 21 * Theme.fontSizeMedium) ? 2 : 1

                Column {
                    width: groups.width / groups.columns

                    SectionHeader {
                        text: qsTr("Developer bridge")
                    }
                    ComboBox {
                        id: workflow

                        objectName: "runtimeWorkflow"
                        width: parent.width
                        label: qsTr("Task")
                        currentIndex: page.initialWorkflow
                        menu: ContextMenu {
                            MenuItem {
                                text: qsTr("React Native · Metro")
                            }
                            MenuItem {
                                text: qsTr("Live logs")
                            }
                            MenuItem {
                                text: qsTr("Install a package")
                            }
                            MenuItem {
                                text: qsTr("Recovery check")
                            }
                            MenuItem {
                                text: qsTr("QNX Momentics")
                            }
                            MenuItem {
                                text: qsTr("Hardware check")
                            }
                            MenuItem {
                                text: qsTr("Metro inspector")
                            }
                        }
                    }
                    SummaryListItem {
                        objectName: "runtimeAccess"
                        visible: !page.momentics
                        enabled: page.canConfigure
                        text: qsTr("Remote connection")
                        description: !page.canConfigure ? qsTr("SSH is unavailable on this system") : !page.remoteOn ? qsTr("Turn on SSH to connect a computer") : !page.host ? qsTr("SSH is on · Connect over USB or join a network") : page.target
                        iconSource: width < 16 * Theme.fontSizeMedium ? "" : "image://theme/icon-m-computer"
                        onClicked: if (enabled)
                            pageStack.push(Qt.resolvedUrl("DeveloperAccessPage.qml"))
                    }
                    ComboBox {
                        id: connection

                        objectName: "runtimeAddress"
                        width: parent.width
                        visible: !page.momentics && page.remoteOn && page.addresses.length > 1
                        label: qsTr("Interface")
                        menu: ContextMenu {
                            Repeater {
                                model: page.addresses
                                MenuItem {
                                    required property var modelData

                                    text: (modelData.kind === "usb" ? qsTr("USB") : modelData.kind === "wifi" ? qsTr("Wi-Fi") : qsTr("Ethernet")) + " · " + modelData.address
                                }
                            }
                        }
                    }
                    TextField {
                        id: qnxTarget

                        objectName: "runtimeQnxTarget"
                        visible: page.momentics
                        width: parent.width
                        label: qsTr("QNX target")
                        placeholderText: qsTr("user@hostname")
                        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                        errorHighlight: text !== "" && !page.validTarget
                        description: errorHighlight ? qsTr("Enter a regular account and host without a password") : ""
                        EnterKey.onClicked: focus = false
                    }
                    Hint {
                        text: page.instructions()
                    }
                    Hint {
                        visible: !!page.command
                        text: qsTr("Verify the SSH host key first. Then run this from the Marathon repository on your computer.")
                    }
                    TextEdit {
                        id: commandText

                        objectName: "runtimeCommand"
                        visible: !!page.command
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2 * Theme.horizontalPageMargin
                        text: page.command
                        readOnly: true
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        selectByMouse: true
                        font.pixelSize: Theme.fontSizeSmall
                        font.family: Theme.fontFamily
                        color: Theme.highlightColor
                        selectionColor: Theme.highlightBackgroundColor
                        Accessible.name: text
                    }
                    SecondaryButton {
                        objectName: "runtimeCopy"
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: !!page.command
                        text: qsTr("Copy command")
                        onClicked: {
                            commandText.selectAll();
                            commandText.copy();
                            commandText.deselect();
                        }
                    }
                }

                Column {
                    width: groups.width / groups.columns

                    SectionHeader {
                        text: qsTr("Apps")
                    }
                    SummaryListItem {
                        objectName: "runtimeApps"
                        text: qsTr("Installed apps")
                        description: qsTr("Inspect permissions and manage local builds")
                        iconSource: width < 16 * Theme.fontSizeMedium ? "" : "image://theme/icon-m-apps"
                        onClicked: pageStack.push(Qt.resolvedUrl("AppManagerPage.qml"))
                    }
                    SummaryListItem {
                        objectName: "runtimeSources"
                        text: qsTr("App sources")
                        description: qsTr("Choose repositories and automatic updates")
                        iconSource: width < 16 * Theme.fontSizeMedium ? "" : "image://theme/icon-m-package"
                        onClicked: pageStack.push(Qt.resolvedUrl("StorePage.qml"))
                    }
                    SectionHeader {
                        text: qsTr("System")
                    }
                    SummaryListItem {
                        objectName: "runtimeUpdates"
                        text: qsTr("Software updates")
                        description: page.updateSummary()
                        iconSource: width < 16 * Theme.fontSizeMedium ? "" : "image://theme/icon-m-update"
                        onClicked: pageStack.push(Qt.resolvedUrl("UpdatesPage.qml"))
                    }
                }
            }
        }

        VerticalScrollDecorator {}
    }
}
