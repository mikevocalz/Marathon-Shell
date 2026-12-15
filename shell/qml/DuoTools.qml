pragma ComponentBehavior: Bound

import QtQuick

// Session-local tools for the simulator. Keep the state outside the
// companion Loader so folding, locking and rotating never discard a note.
Item {
    id: tools

    property int page: 0
    readonly property alias appArea: apps
    property int elapsed: 0
    property double started: 0
    property double now: Date.now()
    readonly property int seconds: Math.floor((elapsed + (started ? now - started : 0)) / 1000)
    readonly property real unit: Math.min(width / 390, height / 340)

    Timer {
        interval: 250
        repeat: true
        running: tools.visible && tools.page === 2 && tools.started > 0
        onTriggered: tools.now = Date.now()
    }
    component ToolButton: Rectangle {
        id: control
        required property string label
        signal clicked
        width: tools.width / 3
        height: 50 * tools.unit
        color: tap.pressed || activeFocus ? "#274351" : "#18242e"
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.onPressAction: clicked()
        Keys.onReturnPressed: clicked()
        Text {
            anchors.centerIn: parent
            color: "#a4efdf"
            font.pixelSize: 15 * tools.unit
            text: control.label
        }
        TapHandler {
            id: tap
            onTapped: control.clicked()
        }
    }
    Row {
        id: bar
        Repeater {
            model: [qsTr("Apps"), qsTr("Scratchpad"), qsTr("Stopwatch")]
            delegate: ToolButton {
                required property string modelData
                required property int index
                label: modelData
                onClicked: tools.page = index
                Rectangle {
                    width: parent.width
                    height: 2
                    anchors.bottom: parent.bottom
                    color: "#a4efdf"
                    visible: parent.index === tools.page
                }
            }
        }
    }
    Item {
        id: apps
        anchors.fill: parent
        anchors.topMargin: bar.height
        visible: tools.page === 0
    }
    Flickable {
        anchors.fill: apps
        visible: tools.page === 1
        enabled: visible
        clip: true
        contentWidth: width
        contentHeight: Math.max(height, note.implicitHeight)
        TextEdit {
            id: note
            objectName: "duoNote"
            padding: 18 * tools.unit
            width: parent.width
            height: Math.max(implicitHeight, tools.height - bar.height)
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
            color: "white"
            font.pixelSize: 20 * tools.unit
            selectByMouse: true
            Accessible.name: qsTr("Session notes")
            Text {
                x: note.padding
                y: note.padding
                visible: note.text.length === 0
                color: "#a7b9ca"
                text: qsTr("Type a note for this session…")
                font: note.font
            }
        }
    }
    Column {
        anchors.centerIn: apps
        visible: tools.page === 2
        enabled: visible
        spacing: 20 * tools.unit
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            font.pixelSize: 56 * tools.unit
            color: "white"
            text: Math.floor(tools.seconds / 60) + ":" + String(tools.seconds % 60).padStart(2, "0")
        }
        Row {
            ToolButton {
                label: tools.started ? qsTr("Pause") : qsTr("Start")
                onClicked: {
                    tools.now = Date.now();
                    if (tools.started) {
                        tools.elapsed += tools.now - tools.started;
                        tools.started = 0;
                    } else {
                        tools.started = tools.now;
                    }
                }
            }
            ToolButton {
                label: qsTr("Reset")
                onClicked: {
                    tools.started = 0;
                    tools.elapsed = 0;
                }
            }
        }
    }
}
