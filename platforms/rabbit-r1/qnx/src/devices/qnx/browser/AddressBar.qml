pragma ComponentBehavior: Bound
import QtQuick
import "Session.js" as Session

Rectangle {
    id: bar
    required property var owner
    property alias field: address
    property bool actionInDock: false
    readonly property bool night: owner.dark
    readonly property color textColor: night ? "#f3fcfb" : "#223733"
    readonly property bool atStart: !owner.pageMode && !owner.editing
    radius: atStart ? 31 : 23
    color: night ? "#ef152f39" : "#f4fcfbf5"
    border.color: owner.editing || owner.focusIndex === 5 ? owner.aqua : night ? "#588989" : "#d6e6df"
    border.width: owner.editing || owner.focusIndex === 5 ? 4 : 2
    Image {
        width: 38
        height: 38
        x: 22
        anchors.verticalCenter: parent.verticalCenter
        visible: bar.atStart
        source: bar.night ? "glyph/search.svg" : "glyph/search-dark.svg"
    }
    Text {
        x: address.x
        width: address.width
        anchors.verticalCenter: parent.verticalCenter
        font.pixelSize: 23 * Math.min(1.25, bar.owner.textScale)
        color: bar.owner.location.startsWith("http:") && !bar.owner.changed ? (bar.night ? "#ffb3a8" : "#963328") : bar.night ? "#d5e4e3" : "#506762"
        elide: Text.ElideRight
        textFormat: Text.PlainText
        visible: !address.activeFocus
        text: bar.owner.changed ? address.text || "Search or enter URL" : bar.owner.busy || bar.owner.message ? Session.origin(bar.owner.requested) : bar.owner.location ? Session.origin(bar.owner.location) : "Search or enter URL"
    }
    TextInput {
        id: address
        x: bar.atStart ? 74 : 21
        y: 0
        width: parent.width - x - (bar.actionInDock ? 21 : 84)
        height: parent.height
        verticalAlignment: TextInput.AlignVCenter
        clip: true
        color: activeFocus ? bar.textColor : "transparent"
        font.pixelSize: 27 * Math.min(bar.owner.textScale, 1.2)
        selectionColor: bar.owner.aqua
        selectedTextColor: "#082b30"
        selectByMouse: true
        maximumLength: 2048
        inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | (bar.owner.tab.privateMode ? Qt.ImhSensitiveData : 0)
        Accessible.name: "Search or enter URL"
        Keys.onPressed: event => {
            if (event.modifiers !== Qt.NoModifier || address.inputMethodComposing || !bar.owner.showMatches)
                return;
            if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                event.accepted = true;
                bar.owner.matchAction("previewMatch", event.key === Qt.Key_Up ? -1 : 1);
            } else if (event.key === Qt.Key_Escape && bar.owner.preview) {
                event.accepted = true;
                bar.owner.clearPreview();
            }
        }
        onAccepted: bar.owner.enter()
        onTextChanged: if (!bar.owner.assigning) {
            // Private and unmatched drafts can change without changing the match list.
            ++bar.owner.searchRevision;
            bar.owner.preview = null;
            bar.owner.changed = true;
        }
        onActiveFocusChanged: if (activeFocus) {
            bar.owner.focusIndex = -1;
            if (!bar.owner.changed && text.length)
                selectAll();
        }
    }
    MouseArea {
        enabled: !address.activeFocus
        anchors.fill: parent
        anchors.rightMargin: bar.actionInDock ? 0 : 82
        onClicked: address.forceActiveFocus()
    }
    Rectangle {
        objectName: "addressAction"
        // The QML action is a host-test affordance. QNX routes submit, stop and
        // retry through the mounted NYC-Tron surface.
        visible: !bar.actionInDock && (board.testing === true || !board.fabricBrowser)
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(64, parent.height - 12)
        height: width
        radius: width * 0.37
        color: action.pressed ? "#b5fff3" : bar.owner.aqua
        readonly property bool stop: bar.owner.busy && !address.activeFocus
        readonly property bool save: !address.activeFocus && !bar.owner.changed && !bar.owner.busy && !!bar.owner.location && !bar.owner.message && !bar.owner.tab.privateMode && Session.safe(bar.owner.location)
        function submit() {
            if (stop)
                bar.owner.run("stop");
            else if (save)
                bar.owner.toggleSave();
            else if (!address.activeFocus && (!bar.owner.changed || !address.text))
                address.forceActiveFocus();
            else
                bar.owner.enter();
        }
        Image {
            width: 34
            height: 34
            anchors.centerIn: parent
            source: "glyph/" + (parent.stop ? "x" : parent.save ? bar.owner.marked ? "check" : "save" : "arrow") + "-dark.svg"
        }
        Accessible.role: Accessible.Button
        Accessible.name: stop ? "Stop loading" : save ? bar.owner.marked ? "Remove bookmark" : "Bookmark" : "Go"
        Accessible.onPressAction: submit()
        MouseArea {
            id: action
            anchors.fill: parent
            anchors.margins: -6
            onClicked: parent.submit()
        }
    }
}
