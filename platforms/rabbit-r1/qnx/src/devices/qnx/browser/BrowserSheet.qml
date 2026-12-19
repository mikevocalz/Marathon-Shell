pragma ComponentBehavior: Bound
import QtQuick
import "Session.js" as Session

Rectangle {
    id: sheet
    required property var owner
    readonly property string mode: owner.overlay
    readonly property var s: owner.session
    readonly property bool edit: mode === "edit"
    readonly property var editor: edit ? (nameInput.activeFocus ? nameInput : urlInput.activeFocus ? urlInput : null) : null
    property int selected: -1
    property int editingIndex: -1
    property string issue: ""
    readonly property var titles: ({
            tabs: "Tabs",
            more: "Menu",
            history: "History",
            bookmarks: "Bookmarks",
            shortcuts: "Shortcuts",
            edit: editingIndex < 0 ? "New shortcut" : "Edit shortcut",
            clear: "Clear browsing history?",
            privacy: "Privacy",
            clearSite: "Clear cookies and cache?",
            clearAll: "Clear history, cookies and cache?",
            remove: "Remove shortcut?"
        })
    readonly property var rows: {
        function item(action, label, index, detail) {
            return {
                action: action,
                label: label,
                n: index,
                detail: detail || ""
            };
        }
        let data = [];
        if (mode === "edit") {
            if (editingIndex >= 0) {
                data.push({
                    action: "left",
                    label: qsTr("Move left"),
                    disabled: editingIndex === 0
                });
                data.push({
                    action: "right",
                    label: qsTr("Move right"),
                    disabled: editingIndex + 1 >= s.shortcuts.length
                });
                data.push(item("remove", qsTr("Remove")));
            }
            data.push(item("cancel", qsTr("Cancel")), item("save", qsTr("Save shortcut")));
        } else if (mode === "tabs") {
            for (let i = 0; i < s.tabs.length; i++) {
                const tab = s.tabs[i];
                const preview = !tab.privateMode && Session.safe(tab.url);
                const label = tab.privateMode ? qsTr("Private tab") : !tab.url ? qsTr("Start page") : preview ? tab.title || Session.origin(tab.url) : qsTr("Tab %1").arg(i + 1);
                data.push(item("switch", label, i, preview ? Session.origin(tab.url) : ""));
            }
            if (s.closed)
                data.push(item("undo", "Undo close"));
            if (s.tabs.length < Session.maxTabs())
                data.push(item("new", "New tab"));
        } else if (mode === "more") {
            data.push(item("home", "Start page"), item("shortcuts", "Edit shortcuts"), item("privacy", "Privacy"));
            if (s.tabs.length < Session.maxTabs())
                data.push(item("private", "New private tab"));
            if (owner.pageMode) {
                if (owner.current > 0)
                    data.push(item("back", "Back"));
                if (owner.current + 1 < owner.history.length)
                    data.push(item("next", "Forward"));
                data.push(item(owner.busy ? "stop" : "reload", owner.busy ? "Stop" : "Reload"), item("tabs", "Tabs"));
                if (owner.location && !owner.tab.privateMode && Session.safe(owner.location))
                    data.push(item("save", owner.marked ? "Remove bookmark" : "Bookmark this page"));
                if (owner.canCopyLink)
                    data.push(item("copyLink", "Copy link"));
                data.push(item("bookmarks", "Bookmarks"), item("history", "History"));
            }
            if (s.closed)
                data.push(item("undo", "Undo close"));
            data.push(item("exit", "Return to Marathon"));
        } else if (mode === "history" || mode === "bookmarks") {
            const items = s[mode];
            for (let i = 0; i < items.length; i++)
                data.push(item("visit", items[i].title, i, Session.origin(items[i].url)));
            if (mode === "history" && items.length)
                data.push(item("clear", "Clear history"));
        } else if (mode === "shortcuts") {
            for (let i = 0; i < s.shortcuts.length; i++)
                data.push(item("edit", s.shortcuts[i].title, i, Session.origin(s.shortcuts[i].url)));
            if (s.shortcuts.length < Session.maxShortcuts())
                data.push(item("add", "Add shortcut"));
        } else if (mode === "privacy") {
            data.push(item("clear", "Clear browsing history"));
            if (owner.webEngineAvailable)
                data.push(item("clearSite", "Clear cookies and cache"), item("clearAll", "Clear history, cookies and cache"));
        } else if (mode === "clear" || mode === "clearSite" || mode === "clearAll" || mode === "remove") {
            const label = mode === "clear" ? "Clear history" : mode === "clearSite" ? "Clear cookies and cache" : mode === "clearAll" ? "Clear history, cookies and cache" : "Remove shortcut";
            data.push(item("cancel", "Cancel"), item("confirm", label));
        }
        return data;
    }
    // The native owner retains the model and actions. NYC-Tron's QNX Sheet
    // owns the production visuals, pointer input and accessibility tree.
    visible: !!mode && (!owner.tronControlsReady || edit)
    color: "#77031219"
    function reset() {
        selected = -1;
        list.positionViewAtBeginning();
        issue = "";
    }
    function back() {
        if (editor) {
            editor.focus = false;
            return;
        }
        owner.openPanel(mode === "clear" ? "history" : mode === "clearSite" || mode === "clearAll" ? "privacy" : mode === "remove" ? "edit" : edit ? "shortcuts" : "");
    }
    function wheel(step) {
        if (!rows.length || editor)
            return;
        do {
            selected = selected === -1 ? (step > 0 ? 0 : rows.length - 1) : (selected + (step > 0 ? 1 : -1) + rows.length) % rows.length;
        } while (rows[selected].disabled)
        if (list.count)
            list.positionViewAtIndex(selected, ListView.Contain);
    }
    function choose() {
        if (editor) {
            editor.focus = false;
            return;
        }
        if (selected < 0 || selected >= rows.length)
            back();
        else
            pick(rows[selected]);
    }
    function pick(row) {
        if (!row || row.disabled)
            return;
        if (edit && row.action === "save")
            saveShortcut();
        else if (edit && row.action === "remove")
            owner.openPanel("remove");
        else if (edit && (row.action === "left" || row.action === "right"))
            move(row.action === "left" ? -1 : 1);
        else if (row.action === "switch")
            owner.tabAction("switch", row.n);
        else if (row.action === "visit")
            owner.visit(s[mode][row.n].url);
        else if (row.action === "edit" || row.action === "add")
            editShortcut(row.action === "add" ? -1 : row.n);
        else if (row.action === "cancel")
            back();
        else if (row.action === "exit") {
            owner.openPanel("");
            owner.shell.goHome();
        } else if (row.action === "confirm") {
            if (mode === "clear" || mode === "clearAll")
                owner.apply(Session.clearHistory(s));
            if (mode === "clearSite" || mode === "clearAll")
                owner.clearSiteData();
            if (mode === "remove")
                owner.apply(Session.removeShortcut(s, editingIndex));
            owner.openPanel(mode === "remove" ? "shortcuts" : mode === "clear" ? "history" : "privacy");
        } else {
            owner.overlay = "";
            owner.run(row.action);
        }
    }
    function editShortcut(i) {
        editingIndex = i;
        nameInput.text = i < 0 ? "" : s.shortcuts[i].title;
        urlInput.text = i < 0 ? "" : s.shortcuts[i].url;
        owner.openPanel("edit");
    }
    function saveShortcut() {
        const next = Session.saveShortcut(s, editingIndex, nameInput.text, urlInput.text);
        if (next === s) {
            issue = "Use a unique website address without a query or fragment.";
            return;
        }
        if (!owner.apply(next, true))
            return;
        owner.openPanel("shortcuts");
    }
    function move(delta) {
        if (owner.apply(Session.moveShortcut(s, editingIndex, editingIndex + delta)))
            editingIndex += delta;
    }
    MouseArea {
        anchors.fill: parent
        onClicked: sheet.back()
    }
    Rectangle {
        id: card
        width: parent.width
        height: Math.min(parent.height, Math.max(222, (sheet.edit ? 374 : Math.max(1, sheet.rows.length) * 88) + 102))
        anchors.bottom: parent.bottom
        color: sheet.owner.paper
        radius: 34
        Rectangle {
            color: parent.color
            width: parent.width
            height: 34
            anchors.bottom: parent.bottom
        }
        MouseArea {
            anchors.fill: parent
        }
        Text {
            x: 26
            y: 24
            width: parent.width - 123
            text: sheet.titles[sheet.mode] || ""
            font.pixelSize: 30 * sheet.owner.textScale
            font.weight: Font.DemiBold
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 20
            color: sheet.owner.ink
        }
        Item {
            width: 88
            height: 81
            visible: !sheet.owner.shortcutActions
            anchors.right: parent.right
            Accessible.role: Accessible.Button
            Accessible.name: "Close"
            Accessible.onPressAction: sheet.back()
            Text {
                anchors.centerIn: parent
                text: "×"
                font.pixelSize: 38
                color: sheet.owner.actionInk
            }
            MouseArea {
                anchors.fill: parent
                onClicked: sheet.back()
            }
        }
        ListView {
            id: list
            x: 18
            y: 83
            width: parent.width - 36
            height: Math.max(0, parent.height - y - 15)
            clip: true
            visible: !sheet.edit
            model: sheet.edit || sheet.owner.tronControlsReady ? [] : sheet.rows
            boundsBehavior: Flickable.StopAtBounds
            delegate: Rectangle {
                id: entry
                required property var modelData
                required property int index
                readonly property bool openTab: modelData.action === "switch"
                readonly property bool remove: openTab || (sheet.mode === "bookmarks" && modelData.action === "visit")
                readonly property bool active: openTab && modelData.n === sheet.s.active
                width: list.width
                height: 88
                radius: 17
                color: entry.active || pointer.pressed ? (sheet.owner.dark ? "#1c4045" : "#d6f2eb") : "transparent"
                border.width: sheet.selected === index ? 3 : 0
                border.color: sheet.owner.actionInk
                Item {
                    width: parent.width - (entry.remove ? 88 : 0)
                    height: parent.height
                    Accessible.role: Accessible.Button
                    Accessible.name: entry.modelData.label
                    Accessible.onPressAction: sheet.pick(entry.modelData)
                    Column {
                        x: 14
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 26
                        spacing: 4
                        Text {
                            text: entry.modelData.label
                            textFormat: Text.PlainText
                            width: parent.width
                            elide: Text.ElideRight
                            font.pixelSize: 23 * sheet.owner.textScale
                            font.weight: Font.Medium
                            color: entry.modelData.action === "confirm" ? (sheet.owner.dark ? "#ff9b93" : "#af211c") : sheet.owner.ink
                        }
                        Text {
                            visible: !!text
                            text: entry.modelData.detail
                            textFormat: Text.PlainText
                            width: parent.width
                            elide: Text.ElideRight
                            font.pixelSize: 17 * Math.min(1.25, sheet.owner.textScale)
                            color: sheet.owner.muted
                        }
                    }
                    MouseArea {
                        id: pointer
                        anchors.fill: parent
                        onClicked: sheet.pick(entry.modelData)
                    }
                }
                Item {
                    visible: entry.remove
                    anchors.right: parent.right
                    width: 88
                    height: parent.height
                    Accessible.role: Accessible.Button
                    Accessible.name: (entry.openTab ? "Close tab " : "Remove bookmark ") + entry.modelData.label
                    function removeItem() {
                        if (entry.openTab)
                            sheet.owner.tabAction("close", entry.modelData.n);
                        else
                            sheet.owner.apply(Session.removeBookmark(sheet.s, sheet.s.bookmarks[entry.modelData.n].url));
                    }
                    Accessible.onPressAction: removeItem()
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        font.pixelSize: 32
                        color: sheet.owner.actionInk
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: parent.removeItem()
                    }
                }
                Rectangle {
                    x: 14
                    y: parent.height - 1
                    width: parent.width - 28
                    height: 1
                    color: sheet.owner.edge
                }
            }
            Text {
                visible: !list.count
                width: parent.width
                y: 22
                horizontalAlignment: Text.AlignHCenter
                color: sheet.owner.muted
                font.pixelSize: 22
                text: sheet.mode === "history" ? "No browsing history" : "No bookmarks yet"
            }
        }
        Column {
            id: form
            x: 20
            y: sheet.editor ? 72 : 86
            width: parent.width - 40
            spacing: 12
            visible: sheet.edit
            Field {
                id: nameBox
                label: "Name"
                maximumLength: 32
                visible: !sheet.editor || control.activeFocus
            }
            Field {
                id: urlBox
                label: "Website address"
                maximumLength: 512
                visible: !sheet.editor || control.activeFocus
            }
            Text {
                visible: !!sheet.issue
                text: sheet.issue
                color: sheet.owner.ink
                width: parent.width
                wrapMode: Text.Wrap
                font.pixelSize: 17
            }
            Row {
                visible: !sheet.owner.shortcutActions && !sheet.editor && sheet.editingIndex >= 0
                spacing: 8
                TronButton {
                    label: "Move left"
                    width: (form.width - 16) / 3
                    height: 58
                    enabled: sheet.editingIndex > 0
                    onClicked: sheet.move(-1)
                }
                TronButton {
                    label: "Move right"
                    width: (form.width - 16) / 3
                    height: 58
                    enabled: sheet.editingIndex + 1 < sheet.s.shortcuts.length
                    onClicked: sheet.move(1)
                }
                TronButton {
                    label: "Remove"
                    width: (form.width - 16) / 3
                    height: 58
                    onClicked: sheet.owner.openPanel("remove")
                }
            }
            TronButton {
                visible: !sheet.owner.shortcutActions && !sheet.editor
                width: form.width
                height: 66
                label: "Save shortcut"
                primary: true
                onClicked: sheet.saveShortcut()
            }
        }
    }
    component Field: Rectangle {
        required property string label
        property alias control: input
        property alias text: input.text
        property alias maximumLength: input.maximumLength
        width: form.width
        height: 68
        radius: 16
        color: sheet.owner.dark ? "#1a343e" : "#ffffff"
        border.color: input.activeFocus ? sheet.owner.actionInk : sheet.owner.edge
        border.width: 2
        Text {
            visible: !input.text
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            text: parent.label
            color: sheet.owner.muted
            font.pixelSize: 21
        }
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            selectByMouse: true
            color: sheet.owner.ink
            font.pixelSize: 23
            Accessible.name: parent.label
        }
    }
    readonly property alias nameInput: nameBox.control
    readonly property alias urlInput: urlBox.control
}
