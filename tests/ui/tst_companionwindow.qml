import QtQuick
import QtTest
import "../../shell/qml"

TestCase {
    id: test
    name: "CompanionWindowTest"
    when: windowShown
    visible: true
    width: 812
    height: 844

    QtObject {
        id: lifecycle
        property var secureApps: []
        property int holds: 0
        signal appUnregistered(string appId)
        function addCapability(id, reason) {
            ++holds;
        }
        function removeCapability(id, reason) {
            --holds;
        }
    }
    Item {
        id: background
        opacity: 0
    }
    Item {
        id: primary
        width: 390
        height: 844
        Item {
            id: app
            anchors.fill: parent
            property bool isNative: true
            property bool isMinimized: false
            property int surfaceId: 6
            property string appName: "Notes"
            property string appId: "notes"
            property var waylandSurface: ({})
            property var surfaceItemRef: ({
                    marathonSurface: {
                        secure: false
                    }
                })
            property int presses: 0
            function minimize() {
                isMinimized = true;
            }
            function stop() {
            }
            function restore() {
                isMinimized = false;
            }
            MouseArea {
                anchors.fill: parent
                onClicked: ++app.presses
            }
        }
    }
    CompanionWindow {
        id: pane
        x: 422
        width: 390
        height: 844
        available: true
        tasks: lifecycle
        candidate: app
        primaryId: "notes"
        minimizeCurrent: () => {
            app.minimize();
            app.anchors.fill = undefined;
            app.parent = background;
            pane.primaryId = "";
        }
    }
    function init() {
        pane.available = true;
        lifecycle.secureApps = [];
        app.parent = primary;
        app.anchors.fill = primary;
        app.appId = "notes";
        app.restore();
        pane.primaryId = app.appId;
    }
    function cleanup() {
        pane.release();
        compare(lifecycle.holds, 0);
    }
    function test_moveAndRelease() {
        verify(pane.canMove);
        mouseClick(pane, 150, 20);
        verify(pane.occupied);
        compare(lifecycle.holds, 1);
        verify(!app.isMinimized);
        pane.primaryId = "clock";
        verify(pane.occupied);
        const old = app.presses;
        mouseClick(pane, 80, 150);
        compare(app.presses, old + 1);
        mouseClick(pane, 150, 20);
        compare(app.parent, background);
        verify(app.isMinimized);
    }
    function test_lockAndUnregister() {
        pane.moveHere();
        pane.available = false;
        verify(!pane.occupied);
        compare(app.parent, background);
        init();
        pane.moveHere();
        lifecycle.appUnregistered("notes");
        verify(!pane.occupied);
    }
    function test_reclaimedByPrimary() {
        pane.moveHere();
        app.parent = primary;
        verify(!pane.occupied);
        compare(app.parent, primary);
        verify(!app.isMinimized);
    }
    function test_policy() {
        lifecycle.secureApps = ["notes"];
        pane.moveHere();
        verify(!pane.occupied);
        lifecycle.secureApps = [];
        pane.moveHere();
        verify(pane.occupied);
        lifecycle.secureApps = ["notes"];
        tryCompare(pane, "occupied", false);
        app.appId = "deckard.test";
        pane.primaryId = app.appId;
        verify(!pane.canMove);
    }
}
