pragma ComponentBehavior: Bound
import QtQuick

// Move the existing view. A second view of the same Wayland surface would
// compete for its buffer, resize events and keyboard focus.
Item {
    id: pane

    required property var tasks
    required property var candidate
    required property var minimizeCurrent
    required property bool available
    required property string primaryId
    property var pinned: null
    property Item parking: null
    property string pinnedId: ""
    readonly property bool occupied: pinnedId !== ""
    readonly property bool canMove: available && !occupied && eligible(candidate) && candidate.appId === primaryId
    readonly property int barHeight: action.visible ? action.height : 0
    readonly property bool protectedWindow: occupied && (!pinned || !eligible(pinned))

    function eligible(app) {
        if (!app || !app.isNative || !app.appId || !app.waylandSurface || app.surfaceId <= 0 || app.appId.startsWith("deckard."))
            return false;
        const item = app.surfaceItemRef;
        return !!item && !(item.marathonSurface && item.marathonSurface.secure) && (tasks.secureApps || []).indexOf(app.appId) < 0;
    }

    function moveHere() {
        if (!canMove)
            return;
        const app = candidate;
        const id = app.appId;
        // Reserve background execution before the minimize can freeze it.
        tasks.addCapability(id, "companion-window");
        minimizeCurrent();
        if (!available || !eligible(app) || !app.isMinimized || !app.parent || primaryId === id) {
            tasks.removeCapability(id, "companion-window");
            return;
        }
        parking = app.parent;
        app.anchors.fill = undefined;
        app.parent = stage;
        app.anchors.fill = stage;
        pinned = app;
        pinnedId = id;
        app.restore();
    }

    function release() {
        if (!occupied)
            return;
        const id = pinnedId;
        const app = pinned;
        pinnedId = "";
        pinned = null;
        if (app && app.parent === stage) {
            if (primaryId !== id) {
                if (app.surfaceItemRef && app.surfaceItemRef.activeFocus)
                    action.forceActiveFocus();
                app.minimize();
                app.stop();
            }
            app.anchors.fill = undefined;
            app.parent = parking;
        }
        parking = null;
        tasks.removeCapability(id, "companion-window");
    }

    onAvailableChanged: if (!available)
        release()
    // Hide immediately. Reparent outside the binding that observes the view.
    function releaseProtected() {
        if (protectedWindow)
            release();
    }
    onProtectedWindowChanged: if (protectedWindow)
        Qt.callLater(releaseProtected)
    onPrimaryIdChanged: if (occupied && primaryId === pinnedId)
        release()
    Component.onDestruction: release()

    Connections {
        target: pane.tasks
        function onAppUnregistered(appId) {
            if (appId === pane.pinnedId)
                pane.release();
        }
    }
    Connections {
        target: pane.pinned
        function onParentChanged() {
            if (pane.pinned && pane.pinned.parent !== stage)
                pane.release();
        }
    }

    Rectangle {
        id: action
        visible: pane.available && (pane.occupied || pane.canMove)
        width: parent.width
        height: Math.max(42, Math.min(pane.height * 0.15, pane.width * 0.12))
        color: tap.pressed || activeFocus ? "#264554" : "#162430"
        activeFocusOnTab: visible
        enabled: visible
        Accessible.role: Accessible.Button
        Accessible.name: caption.text
        Accessible.onPressAction: toggle()
        Keys.onReturnPressed: toggle()
        Keys.onSpacePressed: toggle()
        function toggle() {
            if (pane.occupied)
                pane.release();
            else
                pane.moveHere();
        }
        Text {
            id: caption
            anchors.centerIn: parent
            width: parent.width * 0.92
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            textFormat: Text.PlainText
            font.pixelSize: parent.height * 0.35
            color: "#a4efdf"
            text: pane.occupied ? qsTr("Return to launcher") : pane.canMove ? qsTr("Move %1 here").arg(pane.candidate.appName) : ""
        }
        TapHandler {
            id: tap
            onTapped: action.toggle()
        }
    }
    Item {
        id: stage
        y: pane.barHeight
        width: parent.width
        height: Math.max(0, parent.height - y)
        clip: true
        visible: pane.available && pane.occupied && !pane.protectedWindow
        enabled: visible
    }
}
