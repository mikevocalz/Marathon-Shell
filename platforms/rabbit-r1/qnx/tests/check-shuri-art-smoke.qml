// Host visual test only. Uses production components and the genuine initial
// session. No device calls, network, browser engine or fabrication of page data.
import QtQuick
import "../src/devices/qnx/browser" as Web
import "../src/devices/qnx/browser/Session.js" as Session

Window {
    id: scene
    property int stage: 0
    readonly property var sizes: [[480, 640], [480, 564], [564, 480], [640, 480]]
    readonly property var bounds: sizes[Math.floor(stage / 2)]
    width: bounds[0]
    height: bounds[1]
    visible: true
    QtObject {
        id: board
        readonly property bool fabricBrowser: false
        readonly property bool testing: true
    }
    Item {
        id: view
        anchors.fill: parent
        readonly property bool dark: !!(scene.stage % 2)
        readonly property bool pageMode: false
        readonly property bool editing: false
        readonly property bool showEditorControls: false
        readonly property bool showMatches: false
        readonly property int searchRevision: 0
        readonly property var preview: null
        readonly property bool changed: false
        readonly property bool busy: false
        readonly property string location: ""
        readonly property string message: ""
        readonly property var session: Session.restore({})
        readonly property var tab: Session.current(session)
        readonly property var history: tab.history
        readonly property int current: tab.index
        readonly property int focusIndex: -1
        readonly property int pad: Math.round(width / 24)
        readonly property real textScale: scene.stage % 2 ? 1.6 : 1
        readonly property color aqua: "#60f7df"
        readonly property var shell: ({
                clockSet: true,
                timeText: "10:08 AM",
                now: new Date(2026, 8, 30)
            })
        Web.StartPage {
            owner: view
            anchors.fill: parent
            controlTop: address.y
        }
        Web.AddressBar {
            id: address
            owner: view
            x: view.pad
            width: parent.width - 2 * x
            height: 88
            y: dock.y - height - 8
        }
        Web.BrowserDock {
            id: dock
            owner: view
            x: view.pad
            width: parent.width - 2 * x
            height: 88
            y: parent.height - height - 15
        }
    }
    Timer {
        id: shot
        interval: 300
        running: true
        onTriggered: view.grabToImage(result => {
            const path = (view.dark ? "night-" : "day-") + view.width + "x" + view.height + ".png";
            if (!result.saveToFile(path)) {
                Qt.exit(1);
                return;
            }
            if (scene.stage === 7) {
                Qt.quit();
                return;
            }
            scene.stage++;
            shot.restart();
        })
    }
    Timer {
        interval: 15000
        running: true
        onTriggered: Qt.exit(2)
    }
}
