import QtQuick
import QtQuick.Window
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

    readonly property var names: ["Phone", "Messages", "Email", "Calendar", "Camera", "Gallery", "Music", "Clock", "Notes", "Files", "Calculator", "Settings", "Terminal"]
    readonly property int columns: Grid.columns(width, 0.8, 0, true)
    readonly property int capacity: columns * Grid.rows(height, 69, true)
    property int selected: -1
    property int page: 0
    property string opened: ""

    function step(direction) {
        const index = Grid.wheelIndex(page, selected, capacity, names.length, direction);
        if (index < 0)
            return;
        page = Math.floor(index / capacity);
        selected = index % capacity;
    }

    Shell.WheelNavigation {
        enabled: !root.opened
        onStepped: direction => root.step(direction)
        onActivated: {
            if (root.selected < 0)
                root.step(1);
            else
                root.opened = root.names[root.page * root.capacity + root.selected];
        }
    }
    Shortcut {
        sequence: "R"
        onActivated: {
            const first = root.page * root.capacity + Math.max(0, root.selected);
            root.portrait = !root.portrait;
            root.page = Math.floor(first / root.capacity);
            root.selected = first % root.capacity;
        }
    }
    Shortcut {
        sequence: "Esc"
        onActivated: root.opened = ""
    }
    Text {
        x: 24
        y: 24
        text: "MARATHON   /   R1       •       INPUT PREVIEW"
        font.letterSpacing: 2
        font.pixelSize: 14
        color: "#a3bbd5"
    }
    Grid {
        visible: !root.opened
        x: 20
        y: 92
        columns: root.columns
        Repeater {
            model: Math.min(root.capacity, root.names.length - root.page * root.capacity)
            delegate: Rectangle {
                id: cell
                required property int index
                readonly property string label: root.names[root.page * root.capacity + index] || ""
                width: (root.width - 40) / root.columns
                height: 132
                radius: 24
                color: root.selected === index ? "#324054" : "transparent"
                border.color: root.selected === index ? "#ff7849" : "transparent"
                Image {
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
                    color: "white"
                }
                TapHandler {
                    onTapped: {
                        root.selected = cell.index;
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
        font.pixelSize: 17
        color: "#b9cce4"
    }
    TapHandler {
        enabled: !!root.opened
        onTapped: root.opened = ""
    }
}
