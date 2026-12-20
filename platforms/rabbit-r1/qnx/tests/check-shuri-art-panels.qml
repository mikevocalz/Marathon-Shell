// Isolate the production browser's local routes for offscreen inspection.
import QtQuick
import "../src/devices/qnx/browser" as Web

Window {
    id: scene
    readonly property var stages: ["start", "tabs", "more", "history", "bookmarks", "shortcuts", "edit"]
    property int stage: 0
    width: stage < stages.length ? 480 : 564
    height: stage < stages.length ? 564 : 480
    visible: true
    QtObject {
        id: board
        readonly property bool fabricBrowser: false
        readonly property bool testing: true
        readonly property bool webEngine: false
        readonly property bool pageJs: false
    }
    QtObject {
        id: controller
        readonly property var palette: scene.palette
        property var browserSession: null
        property var browserDrafts: ({})
        property string browserTitle: ""
        property string browserAddress: ""
        property bool clockSet: true
        property string timeText: "11:09 AM"
        property date now: new Date(2026, 8, 30)
        property var dataStore: ({})
        function commit(changes) {
            dataStore = Object.assign({}, dataStore, changes);
            return true;
        }
    }
    Web.Browser {
        id: view
        anchors.fill: parent
        shell: controller
    }
    Timer {
        id: shot
        interval: 220
        running: true
        onTriggered: view.grabToImage(result => {
            const path = scene.stages[scene.stage % scene.stages.length] + "-" + view.width + "x" + view.height + ".png";
            if (!result.saveToFile(path)) {
                Qt.exit(1);
                return;
            }
            if (scene.stage === 2 * scene.stages.length - 1) {
                Qt.quit();
                return;
            }
            scene.stage++;
            const page = scene.stages[scene.stage % scene.stages.length];
            if (page === "edit")
                view.panel.editShortcut(0);
            else if (page === "start") {
                view.overlay = "";
                view.forceActiveFocus();
            } else
                view.openPanel(page);
            shot.restart();
        })
    }
    Timer {
        interval: 15000
        running: true
        onTriggered: Qt.exit(2)
    }
}
