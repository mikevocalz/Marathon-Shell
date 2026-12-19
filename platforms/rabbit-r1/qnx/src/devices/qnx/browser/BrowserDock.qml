pragma ComponentBehavior: Bound
import QtQuick
import "react/address-keys.js" as KeysLayout
import "Session.js" as Session

Item {
    id: dock
    required property var owner
    signal layoutChanged
    // Once the width is capped a resize can move the whole hit area without
    // resizing it. Reject queued activations from the previous position too.
    onXChanged: layoutChanged()
    onYChanged: layoutChanged()
    onWidthChanged: layoutChanged()
    onHeightChanged: layoutChanged()
    readonly property bool tronReady: board.fabricBrowser && fabric.mounted && !fabric.failed && width >= 220 && height >= 44
    // Native text fields keep the draft and IME. The Fabric surface receives
    // only shortcut commands, never the draft name or URL.
    readonly property bool editActions: owner.overlay === "edit" && !owner.panel.editor && board.fabricBrowser && fabric.mounted && !fabric.failed && owner.width >= 260 && owner.height >= 420
    // Expanding the dock changes its own size. Decide eligibility from the host.
    readonly property bool sheetMode: !!owner.overlay && owner.overlay !== "edit" && board.fabricBrowser && fabric.mounted && !fabric.failed && owner.width >= 220 && owner.height >= 44
    readonly property var actions: owner.pageMode ? ["back", "next", owner.busy ? "stop" : "reload", "tabs", "more"] : ["history", "bookmarks", "new", "tabs", "more"]
    readonly property var names: ({
            history: "History",
            bookmarks: "Bookmarks",
            new: "New tab",
            tabs: "Tabs",
            more: "More",
            back: "Back",
            next: "Forward",
            reload: owner.message ? "Try again" : "Reload",
            stop: "Stop loading"
        })
    readonly property bool inserting: !!owner.showEditorControls && !owner.showMatches
    readonly property int submitKind: owner.showEditorControls && !owner.preview ? Session.submitKind(owner.input.text) : 0
    readonly property var keys: inserting ? KeysLayout.addressKeys(width, submitKind) : []
    readonly property var model: ({
            addressKeys: inserting,
            revision: owner.searchRevision,
            submitKind: dock.submitKind,
            matchCount: owner.showMatches ? owner.matches.length : 0,
            matchPosition: owner.preview ? owner.preview.index + 1 : 0,
            switchTab: !!owner.preview && owner.preview.row.kind === "tab",
            back: owner.current > 0 || !!owner.message || owner.busy,
            next: owner.current + 1 < owner.history.length && !owner.busy,
            page: owner.pageMode,
            busy: owner.busy,
            retry: !!owner.message && !owner.busy,
            tabCount: owner.session.tabs.length,
            focusIndex: owner.focusIndex,
            dark: owner.dark,
            sheetJson: sheetMode || editActions ? dock.sheetSnapshot() : ""
        })
    function sheetSnapshot() {
        const rows = owner.panel.rows.map((row, index) => ({
                    index: index,
                    disabled: !!row.disabled,
                    label: String(row.label || "").slice(0, 96),
                    detail: String(row.detail || "").slice(0, 256),
                    selected: owner.panel.selected >= 0 ? owner.panel.selected === index : row.action === "switch" && row.n === owner.session.active,
                    removable: row.action === "switch" || (owner.overlay === "bookmarks" && row.action === "visit"),
                    removeLabel: row.action === "switch" ? qsTr("Close tab %1").arg(row.label.slice(0, 96)) : owner.overlay === "bookmarks" && row.action === "visit" ? qsTr("Remove bookmark %1").arg(row.label.slice(0, 96)) : ""
                }));
        return JSON.stringify({
            editor: editActions,
            title: String(owner.panel.titles[owner.overlay] || "Browser").slice(0, 96),
            rows: rows
        });
    }
    Rectangle {
        visible: dock.owner.pageMode && !dock.editActions && !dock.sheetMode
        anchors.fill: parent
        anchors.margins: -20
        color: "#081e28"
    }
    Item {
        id: fabric
        anchors.fill: parent
        property bool mounted: false
        property bool failed: false
        visible: board.fabricBrowser && !failed && width >= 220 && height >= 44
        enabled: visible && dock.visible
        function browserAction(action, revision) {
            if (!visible || !mounted || !dock.visible || revision !== dock.owner.searchRevision)
                return;
            if (dock.owner.editing && dock.owner.input.inputMethodComposing)
                return;
            if (dock.sheetMode || dock.editActions) {
                if (action === "sheetClose") {
                    dock.owner.panel.back();
                    return;
                }
                const pick = /^sheetPick:(\d+)$/.exec(action);
                const remove = /^sheetRemove:(\d+)$/.exec(action);
                const index = Number((pick || remove || [])[1]);
                if (!Number.isInteger(index) || index < 0 || index >= dock.owner.panel.rows.length)
                    return;
                const row = dock.owner.panel.rows[index];
                if (pick)
                    dock.owner.panel.pick(row);
                else if (row.action === "switch")
                    dock.owner.tabAction("close", row.n);
                else if (dock.owner.overlay === "bookmarks" && row.action === "visit")
                    dock.owner.apply(Session.removeBookmark(dock.owner.session, dock.owner.session.bookmarks[row.n].url));
                return;
            }
            if (action === "submitAddress") {
                if (!dock.submitKind || !dock.owner.editing || dock.owner.preview)
                    return;
                ++dock.owner.searchRevision;
                dock.owner.enter();
                return;
            }
            if (dock.inserting) {
                const key = dock.keys.find(item => item.action === action);
                if (key)
                    dock.owner.shell.typeAddress(key.text);
                return;
            }
            if (dock.owner.showMatches)
                dock.owner.matchAction(action);
            else if (dock.actions.includes(action)) {
                if ((action === "back" && !dock.model.back) || (action === "next" && !dock.model.next))
                    return;
                dock.owner.run(action);
            }
        }
        function start() {
            if (!board.fabricBrowser || failed || mounted || width < 220 || height < 44)
                return;
            mounted = board.mountControls(fabric);
            failed = !mounted || !board.updateControls(dock.model);
        }
        Component.onCompleted: if (board.fabricBrowser)
            Qt.callLater(start)
        onWidthChanged: if (board.fabricBrowser && !mounted)
            Qt.callLater(start)
        Component.onDestruction: if (mounted)
            board.releaseControls()
        Connections {
            target: dock
            function onModelChanged() {
                if (fabric.mounted && !fabric.failed)
                    fabric.failed = !board.updateControls(dock.model);
            }
        }
    }
    Repeater {
        model: dock.keys
        delegate: Item {
            required property var modelData
            objectName: modelData.action
            x: modelData.x
            width: modelData.width
            height: dock.height
            Accessible.role: Accessible.Button
            Accessible.name: modelData.label
            Accessible.onPressAction: if (visible && enabled)
                fabric.browserAction(modelData.action, dock.owner.searchRevision)
        }
    }
    SearchAccessibility {
        anchors.fill: parent
        snapshot: dock.owner.showMatches ? dock.model : null
        onInvoked: (action, version) => fabric.browserAction(action, version)
    }
    // The target Qt/React host does not yet expose Fabric accessibility.
    // Mirror only the mounted NYC-Tron sheet semantics. These items draw
    // nothing, accept no pointer input and dispatch through the same stale
    // revision checks as the React controls.
    Item {
        objectName: "sheetA11yClose"
        visible: dock.sheetMode
        enabled: visible
        x: Math.max(0, dock.width - width)
        width: 56
        height: 56
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Close")
        Accessible.onPressAction: if (visible && enabled)
            fabric.browserAction("sheetClose", dock.owner.searchRevision)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                event.accepted = true;
                if (!event.isAutoRepeat)
                    fabric.browserAction("sheetClose", dock.owner.searchRevision);
            }
        }
    }
    Repeater {
        model: dock.sheetMode || dock.editActions ? dock.owner.panel.rows : []
        delegate: Item {
            id: sheetSemantics

            required property int index
            required property var modelData
            readonly property bool removable: modelData.action === "switch" || (dock.owner.overlay === "bookmarks" && modelData.action === "visit")
            readonly property bool selected: dock.owner.panel.selected >= 0 ? dock.owner.panel.selected === index : modelData.action === "switch" && modelData.n === dock.owner.session.active
            objectName: "sheetA11yRow_" + index
            x: 16
            y: (dock.sheetMode ? 64 : 0) + index * 48
            width: Math.max(44, dock.width - 32 - (removable ? 48 : 0))
            height: 48
            enabled: !modelData.disabled
            activeFocusOnTab: enabled
            Accessible.role: Accessible.Button
            Accessible.selected: selected
            Accessible.name: String(modelData.label || "") + (modelData.detail ? ", " + modelData.detail : "")
            Accessible.onPressAction: if (visible && enabled && (dock.sheetMode || dock.editActions))
                fabric.browserAction("sheetPick:" + index, dock.owner.searchRevision)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    event.accepted = true;
                    if (!event.isAutoRepeat)
                        fabric.browserAction("sheetPick:" + index, dock.owner.searchRevision);
                }
            }
            onActiveFocusChanged: if (activeFocus && (dock.sheetMode || dock.editActions))
                dock.owner.panel.selected = index
            Item {
                objectName: "sheetA11yRemove_" + sheetSemantics.index
                visible: sheetSemantics.removable
                enabled: visible
                x: sheetSemantics.width
                width: 48
                height: 48
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: sheetSemantics.modelData.action === "switch" ? qsTr("Close tab %1").arg(sheetSemantics.modelData.label) : qsTr("Remove bookmark %1").arg(sheetSemantics.modelData.label)
                Accessible.onPressAction: if (visible && enabled && dock.sheetMode)
                    fabric.browserAction("sheetRemove:" + sheetSemantics.index, dock.owner.searchRevision)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        event.accepted = true;
                        if (!event.isAutoRepeat)
                            fabric.browserAction("sheetRemove:" + sheetSemantics.index, dock.owner.searchRevision);
                    }
                }
            }
        }
    }
    Row {
        anchors.fill: parent
        Repeater {
            model: dock.owner.showEditorControls || dock.sheetMode || dock.editActions ? [] : dock.actions
            delegate: Item {
                id: key
                required property string modelData
                required property int index
                objectName: "dock_" + modelData
                // The QML drawing exists only for isolated host fixtures.
                // A QNX image is configured only with the NYC-Tron Fabric SDK.
                readonly property bool fallback: board.testing === true && !dock.tronReady
                readonly property bool selected: dock.owner.focusIndex === index
                width: dock.width / 5
                height: dock.height
                enabled: modelData === "back" ? dock.model.back : modelData === "next" ? dock.model.next : true
                Accessible.role: Accessible.Button
                Accessible.name: dock.names[modelData] + (modelData === "tabs" ? ", " + dock.model.tabCount : "")
                Accessible.onPressAction: if (visible && enabled) {
                    if (fallback)
                        dock.owner.run(modelData);
                    else
                        fabric.browserAction(modelData, dock.owner.searchRevision);
                }
                Rectangle {
                    visible: key.fallback
                    width: parent.width - 8
                    height: parent.height - 8
                    anchors.centerIn: parent
                    color: key.index === 2 ? dock.owner.aqua : pointer.pressed ? "#44666d" : "transparent"
                    border.color: key.selected ? dock.owner.aqua : "transparent"
                    border.width: 3
                    radius: 27
                    opacity: key.enabled ? 1 : 0.38
                    Image {
                        anchors.centerIn: parent
                        width: 44
                        height: 44
                        visible: key.modelData !== "tabs"
                        source: visible ? "glyph/" + key.modelData + ".svg" : ""
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: 41
                        height: width
                        radius: 11
                        visible: key.modelData === "tabs"
                        color: "transparent"
                        border.width: 3
                        border.color: "white"
                        Text {
                            anchors.centerIn: parent
                            text: dock.model.tabCount
                            color: "white"
                            font.pixelSize: 22
                            font.weight: Font.DemiBold
                        }
                    }
                }
                MouseArea {
                    id: pointer
                    anchors.fill: parent
                    enabled: key.fallback
                    onClicked: dock.owner.run(key.modelData)
                }
            }
        }
    }
}
