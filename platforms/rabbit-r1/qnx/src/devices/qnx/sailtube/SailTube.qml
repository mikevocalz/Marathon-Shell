import QtQuick
import ".." as R1

/**
 * Hosts the SailTube app, which draws its own controls in React Native. The
 * shell sends it the wheel and side button, and reads from it only which text
 * field to type into and whether a video is moving.
 */
Item {
    id: view
    required property bool foreground
    property QtObject app: null
    property bool failed: false
    readonly property bool watching: foreground && !!app && app.showingVideo
    readonly property Item editTarget: app ? app.editTarget : null
    function input(kind, steps) {
        if (app)
            app.sendInput(kind, steps);
    }
    onForegroundChanged: if (app)
        app.setForeground(foreground)
    function start() {
        if (app || failed || !foreground || surface.width < 220 || surface.height < 220)
            return;
        app = board.mountSailTube(surface);
        failed = !app;
    }
    // The first layout gives the surface its size.
    Timer {
        interval: 1
        running: view.foreground && !view.app && !view.failed
        repeat: true
        onTriggered: view.start()
    }
    Item {
        id: surface
        anchors.fill: parent
    }
    Text {
        anchors.centerIn: parent
        width: parent.width - 2 * R1.R1Theme.spacing.xxl
        visible: view.failed
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: qsTr("SailTube couldn’t start. Close it and open it again.")
        color: R1.R1Theme.colors.textPrimary
        font.pixelSize: R1.R1Theme.typography.sizeBody
        Accessible.role: Accessible.AlertMessage
    }
}
