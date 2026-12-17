import QtQuick
import QtQuick.Window
import "../../../shell/qml/ui" as Chrome
import "../../../shell/qml/components" as Shell
import "../../../shell/qml/core/LauncherGrid.js" as Grid

// Host input fixture. The shell itself uses the filtered app model.
Window {
    id: root
    visible: true
    property bool portrait: false
    width: portrait ? 480 : 640
    height: portrait ? 640 : 480
    title: "Marathon • R1 input preview"
    color: "#10151e"

    readonly property var names: ["Phone", "Messages", "Email", "Calendar", "Camera", "Gallery", "Music", "Clock", "Notes", "Maps", "Calculator", "Settings", "Terminal"]
    readonly property int columns: Grid.columns(width, 0.8, 0, true)
    readonly property int capacity: columns * Grid.rows(height, 69, true)
    // Keep the global index stable while the window and its bindings resize.
    property int selectedApp: -1
    readonly property int selected: selectedApp < 0 ? -1 : selectedApp % capacity
    readonly property int page: selectedApp < 0 ? 0 : Math.floor(selectedApp / capacity)
    property string opened: ""

    function step(direction) {
        const index = Grid.wheelIndex(page, selected, capacity, names.length, direction);
        if (index < 0)
            return;
        selectedApp = index;
    }

    // Exercise the same signal handlers used by keyboard shortcuts on a
    // headless Qt kit. Leave real input and display testing to the target.
    Timer {
        interval: 100
        repeat: true
        running: Qt.application.arguments.indexOf("--self-test") >= 0
        property int phase: 0
        onTriggered: {
            if (phase === 0) {
                for (let i = 0; i < 11; ++i)
                    wheel.stepped(1);
                if (root.capacity !== 10 || root.page !== 1 || root.selected !== 0)
                    return Qt.exit(2);
                root.portrait = true;
            } else if (phase === 1) {
                wheel.activated();
                if (root.capacity !== 12 || root.opened !== "Calculator" || wheel.enabled)
                    return Qt.exit(3);
                root.opened = "";
                wheel.stepped(1);
                wheel.stepped(1);
                wheel.stepped(1);
                if (root.selectedApp !== 12 || root.page !== 1)
                    return Qt.exit(4);
                root.portrait = false;
            } else {
                wheel.stepped(-1);
                wheel.activated();
                if (root.page !== 1 || root.opened !== "Settings")
                    return Qt.exit(5);
                console.log("Compact navigation passed");
                Qt.quit();
            }
            ++phase;
        }
    }

    Shell.WheelNavigation {
        id: wheel
        enabled: !root.opened
        onStepped: direction => root.step(direction)
        onActivated: {
            if (root.selected < 0)
                root.step(1);
            else
                root.opened = root.names[root.selectedApp];
        }
    }
    Shortcut {
        sequence: "R"
        onActivated: root.portrait = !root.portrait
    }
    Shortcut {
        sequence: "Esc"
        onActivated: root.opened = ""
    }
    Chrome.MLightField {
        anchors.fill: parent
        accent: "#5ef6de"
        ground: "#06121f"
    }
    Text {
        x: 26
        y: 24
        text: root.opened ? "Marathon" : "Apps"
        font.pixelSize: 32
        font.weight: Font.DemiBold
        color: "white"
    }
    Row {
        visible: !root.opened
        anchors.right: parent.right
        anchors.rightMargin: 28
        y: 46
        spacing: 6
        Repeater {
            model: Grid.pageCount(root.names.length, root.capacity)
            Rectangle {
                required property int index
                width: index === root.page ? 24 : 6
                height: 6
                radius: height / 2
                color: index === root.page ? "#5ef6de" : "#64808f"
            }
        }
    }
    Grid {
        visible: !root.opened
        x: 20
        y: 92
        columns: root.columns
        Repeater {
            model: Math.min(root.capacity, root.names.length - root.page * root.capacity)
            delegate: Item {
                id: cell
                required property int index
                readonly property string label: root.names[root.page * root.capacity + index] || ""
                width: (root.width - 40) / root.columns
                height: 132
                Chrome.MFocusPlate {
                    anchors.fill: parent
                    anchors.margins: 3
                    visible: root.selected === cell.index
                    accent: "#5ef6de"
                    corner: 14
                    stroke: 2
                }
                Text {
                    visible: icon.status === Image.Error
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 24
                    text: cell.label.slice(0, 1)
                    color: "#5ef6de"
                    font.pixelSize: 40
                }
                Image {
                    id: icon
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 14
                    sourceSize.width: 69
                    sourceSize.height: 69
                    source: cell.label ? "../../../apps/" + cell.label.toLowerCase() + "/assets/icon.svg" : ""
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 92
                    text: cell.label
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    color: "white"
                }
                TapHandler {
                    onTapped: {
                        root.selectedApp = root.page * root.capacity + cell.index;
                        root.opened = cell.label;
                    }
                }
            }
        }
    }
    Text {
        anchors.centerIn: parent
        text: root.opened
        color: "white"
        font.pixelSize: 36
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height - 60
        text: root.opened ? "Sample selection   •   Tap or Esc to return" : "↑ ↓ Browse    Return Select    R Rotate    " + (root.page + 1) + " / " + Grid.pageCount(root.names.length, root.capacity)
        font.pixelSize: 16
        color: "#b9cce4"
    }
    TapHandler {
        enabled: !!root.opened
        onTapped: root.opened = ""
    }
}
