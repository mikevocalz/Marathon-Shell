pragma ComponentBehavior: Bound
import QtQuick
import "Session.js" as Session
import "Tron.js" as Theme

Rectangle {
    id: browser
    required property var shell
    readonly property bool dark: board.testing ? shell.palette.window.hslLightness < 0.5 : Qt.styleHints.colorScheme === Qt.ColorScheme.Dark || (Qt.styleHints.colorScheme !== Qt.ColorScheme.Light && shell.palette.window.hslLightness < 0.5)
    readonly property color ink: dark ? Theme.text : "#142f32"
    readonly property color muted: dark ? "#b1c6ce" : "#425960"
    readonly property color paper: dark ? "#0c1e29" : "#f5f8f6"
    readonly property color aqua: "#60f7df"
    readonly property color edge: dark ? "#36515c" : "#ccd9d6"
    readonly property color actionInk: dark ? aqua : "#066455"
    readonly property real textScale: Math.max(1, Math.min(1.6, Qt.application.font.pixelSize / 16))
    // Keep the start controls together in a wide window. Page chrome still
    // spans the viewport and the compact device retains its original insets.
    readonly property int pad: Math.max(12, Math.round(width / 24), pageMode && !editing ? 0 : Math.floor((width - 620) / 2))
    readonly property bool editing: address.activeFocus
    readonly property var editTarget: editing ? address : sheet.editor
    readonly property string engine: board.webEngine ? "WebEngine" : board.pageJs ? "QuickJS" : "Reader"
    readonly property bool webEngineAvailable: board.webEngine
    readonly property var tab: Session.current(session)
    readonly property string location: tab.url
    readonly property var history: tab.history
    readonly property int current: tab.index
    readonly property var bookmarks: session.bookmarks
    readonly property bool marked: bookmarks.some(b => b.url === location)
    readonly property bool canCopyLink: !tab.privateMode && Session.safe(location)
    readonly property bool pageMode: !!location || busy || !!message
    readonly property bool showDock: !editing && !overlay
    readonly property bool tronControlsReady: dock.tronReady
    readonly property bool shortcutActions: dock.editActions
    readonly property Item documentView: page.visible && !overlay && !editing && !board.webEngine ? page.item : null
    readonly property bool scrolling: !!documentView && documentView.moving
    readonly property real scrollOffset: !page.item ? 0 : board.webEngine ? page.item.scrollPosition.y : page.item.contentY
    property alias input: addressBar.field
    property alias panel: sheet
    property var session: shell.browserSession || Session.restore(shell.dataStore)
    property string overlay: ""
    property string message: ""
    property string notification: ""
    property bool busy: false
    property bool changed: false
    property var preview: null
    property int searchRevision: 0
    readonly property bool showEditorControls: editing && dock.tronReady
    readonly property real restingDockY: height - 88 - 17
    onEditingChanged: ++searchRevision
    onOverlayChanged: ++searchRevision
    onSessionChanged: ++searchRevision
    onBusyChanged: ++searchRevision
    onMessageChanged: ++searchRevision
    onRequestedChanged: ++searchRevision
    onMatchesChanged: ++searchRevision
    onPreviewChanged: ++searchRevision
    readonly property var matches: editing && changed && !tab.privateMode && dock.tronReady ? (preview ? preview.rows : Session.localResults(session, address.text)) : []
    readonly property bool showMatches: matches.length > 0
    onShowMatchesChanged: if (!showMatches && preview)
        clearPreview()
    function clearPreview() {
        if (!preview)
            return;
        const draft = preview.draft;
        preview = null;
        setAddress(draft.query);
        address.select(draft.anchor, draft.caret);
        changed = true;
    }
    function hasMatch(row) {
        return Session.localResults(session, preview.draft.query).some(r => r.kind === row.kind && r.value === row.value && r.tabId === row.tabId);
    }
    function matchAction(action, step) {
        if (!showMatches || address.inputMethodComposing)
            return;
        if (action === "cancelMatch") {
            clearPreview();
            return;
        }
        if (action === "previewMatch") {
            const rows = matches;
            const index = preview ? (preview.index + (step < 0 ? -1 : 1) + rows.length) % rows.length : step < 0 ? rows.length - 1 : 0;
            // The wheel can outlive the history, bookmark or tab behind a row.
            if (preview && !hasMatch(rows[index])) {
                clearPreview();
                return;
            }
            const draft = preview ? preview.draft : {
                query: address.text,
                caret: address.cursorPosition,
                anchor: address.cursorPosition === address.selectionStart ? address.selectionEnd : address.selectionStart
            };
            preview = {
                rows: rows,
                index: index,
                row: rows[index],
                draft: draft
            };
            assigning = true;
            address.text = preview.row.value;
            address.cursorPosition = 0;
            assigning = false;
        } else if (action === "acceptMatch" && preview) {
            const row = preview.row;
            const valid = address.text === row.value && hasMatch(row);
            clearPreview();
            if (!valid)
                return;
            if (row.kind === "tab") {
                const index = Session.resolveMatch(session, row);
                if (index >= 0)
                    tabAction("switch", index);
            } else
                visit(row.value);
        }
    }
    property bool assigning: false
    property bool restoring: false
    property string requested: ""
    property int going: -1
    property int focusIndex: -1
    property real restoreY: 0
    property bool initialized: false
    property bool saved: true
    color: pageMode ? (dark ? Theme.background : paper) : "#061a20"
    clip: true

    function notice(text) {
        notification = text;
        noticeTimer.restart();
    }
    Timer {
        id: noticeTimer
        interval: 2300
        onTriggered: browser.notification = ""
    }
    function apply(next, durable) {
        if (next === session)
            return false;
        const delta = Session.persist(next, shell.dataStore);
        saved = !!delta && shell.commit(delta);
        if (!saved) {
            notice("Couldn’t save this change on the device.");
            if (durable)
                return false;
        }
        session = next;
        shell.browserSession = session;
        return true;
    }
    function setAddress(text) {
        assigning = true;
        address.text = text;
        address.cursorPosition = text.length;
        assigning = false;
        changed = false;
    }
    function rememberDraft() {
        if (preview)
            clearPreview();
        const drafts = shell.browserDrafts;
        if (changed || editing || (busy && !restoring) || message)
            drafts[tab.id] = {
                text: address.text,
                start: address.selectionStart,
                end: address.selectionEnd,
                cursor: address.cursorPosition,
                focused: editing
            };
        else
            delete drafts[tab.id];
    }
    function resumeInput() {
        const draft = shell.browserDrafts[tab.id];
        if (!draft)
            return;
        setAddress(draft.text);
        changed = true;
        if (draft.focused)
            address.forceActiveFocus();
        if (draft.start !== draft.end)
            address.select(draft.cursor === draft.start ? draft.end : draft.start, draft.cursor);
        else
            address.cursorPosition = draft.cursor;
    }
    function snapshot() {
        rememberDraft();
        if (location && !busy && !message && page.item)
            apply(Session.setScroll(session, scrollOffset));
        shell.browserSession = session;
    }
    function cancel() {
        busy = false;
        if (page.item)
            page.item.stop();
        going = -1;
        restoring = false;
    }
    function suspend() {
        snapshot();
        cancel();
    }
    function labelTile() {
        const publicPage = !tab.privateMode && location && Session.safe(location);
        shell.browserTitle = tab.privateMode ? qsTr("Private tab") : publicPage ? tab.title : qsTranslate("R1Apps", "Browser");
        shell.browserAddress = publicPage ? Session.origin(location) : "";
    }
    function activate() {
        focusIndex = -1;
        overlay = "";
        message = "";
        requested = "";
        address.focus = false;
        setAddress(location);
        labelTile();
        if (location)
            visit(location, current, true);
        else
            page.active = false;
        if (initialized)
            resumeInput();
    }
    function tabAction(what, index) {
        if (what === "switch" && index === session.active) {
            overlay = "";
            return;
        }
        if ((what === "new" || what === "private" || what === "undo") && session.tabs.length >= Session.maxTabs()) {
            notice("Close a tab to open another.");
            return;
        }
        snapshot();
        const old = tab.id;
        const next = what === "switch" ? Session.switchTab(session, index) : what === "close" ? Session.closeTab(session, index) : what === "undo" ? Session.undoClose(session) : what === "home" ? Session.home(session) : Session.newTab(session, what === "private");
        if (next === session)
            return;
        const clearPrivate = Session.hasPrivateTabs(session) && !Session.hasPrivateTabs(next);
        if (what === "close")
            delete shell.browserDrafts[session.tabs[index].id];
        if (what === "home")
            delete shell.browserDrafts[old];
        const refresh = old !== Session.current(next).id || what === "home";
        if (refresh) {
            cancel();
            page.active = false;
        }
        if (clearPrivate && profiles.item)
            profiles.item.clearPrivateData();
        apply(next);
        if (refresh)
            activate();
        if (what === "close")
            openPanel("tabs");
    }
    function enter() {
        if (preview) {
            matchAction("acceptMatch");
            return;
        }
        const result = Session.resolve(address.text);
        if (!result.url || !board.webAddress(result.url)) {
            notice(result.error || "Enter an HTTP or HTTPS address.");
            return;
        }
        visit(result.url);
    }
    function visit(url, index, restore) {
        if (!board.webAddress(url)) {
            notice("Enter an HTTP or HTTPS address.");
            return;
        }
        address.focus = false;
        focusIndex = -1;
        overlay = "";
        cancel();
        going = index === undefined ? -1 : index;
        restoring = !!restore;
        restoreY = restoring ? tab.scroll : 0;
        if (!restoring)
            delete shell.browserDrafts[tab.id];
        requested = url;
        message = "";
        setAddress(url);
        if (!page.active) {
            if (board.webEngine && !profiles.item) {
                rejected("Private browser storage is unavailable.");
                return;
            }
            // Apply the privacy mode as an initial property. WebEngine never
            // creates a view against the ordinary profile before a private
            // navigation, and switching tabs has already destroyed the old
            // document above.
            page.setSource(Qt.resolvedUrl(board.webEngine ? "WebEngineSurface.qml" : "ReaderSurface.qml"), board.webEngine ? {
                privateMode: tab.privateMode,
                normalProfile: profiles.item.normalProfile,
                privateProfile: profiles.item.privateProfile
            } : {});
            page.active = true;
        }
        if (!page.item) {
            rejected("Page renderer unavailable.");
            return;
        }
        busy = true;
        page.item.navigate(url);
    }
    function arrived(url, title) {
        if (!board.webAddress(url)) {
            rejected("This address is unavailable.");
            return;
        }
        const record = busy && !restoring && going !== current;
        const y = restoreY;
        apply(Session.arrive(session, url, title, going, Date.now(), record || (busy && !restoring && going < 0)));
        going = -1;
        message = "";
        busy = false;
        restoring = false;
        restoreY = 0;
        if (!changed && !editing)
            setAddress(url);
        labelTile();
        if (y > 0)
            Qt.callLater(function () {
                if (page.item && browser.location === url && !browser.busy)
                    page.item.step(y / 68);
            });
    }
    function rejected(reason) {
        busy = false;
        restoring = false;
        message = reason || "Page unavailable. Check your connection.";
    }
    function toggleSave() {
        if (!location || tab.privateMode)
            return;
        if (!marked && !Session.safe(location)) {
            notice("This link contains private data and can’t be saved.");
            return;
        }
        if (!apply(Session.toggleBookmark(session), true)) {
            if (saved)
                notice("Remove a bookmark to make room.");
        } else
            notice(marked ? "Bookmark saved" : "Bookmark removed");
    }
    function clearSiteData() {
        if (!board.webEngine || !profiles.item) {
            notice("Cookies and cache are unavailable in reader mode.");
            return false;
        }
        profiles.item.clearSiteData();
        notice("Cookies and cache cleared.");
        return true;
    }
    function copyLink() {
        if (!canCopyLink)
            return false;
        copyBuffer.text = location;
        copyBuffer.selectAll();
        copyBuffer.copy();
        copyBuffer.clear();
        notice("Link copied.");
        return true;
    }
    function openPanel(name) {
        address.focus = false;
        focusIndex = -1;
        overlay = name;
        sheet.reset();
    }
    function back() {
        if (preview) {
            clearPreview();
            return;
        }
        if (editTarget) {
            editTarget.focus = false;
            return;
        }
        if (overlay) {
            sheet.back();
            return;
        }
        if (busy || message) {
            cancel();
            message = "";
            activate();
            return;
        }
        if (current > 0) {
            visit(history[current - 1], current - 1);
            return;
        }
        shell.goHome();
    }
    function run(action) {
        focusIndex = -1;
        if (action === "back")
            back();
        else if (action === "next" && current + 1 < history.length)
            visit(history[current + 1], current + 1);
        else if (action === "stop") {
            const pending = going;
            cancel();
            going = pending;
            rejected("Loading stopped.");
        } else if (action === "reload") {
            if (message && requested)
                visit(requested, going);
            else if (location)
                visit(location, current);
        } else if (action === "new" || action === "private" || action === "home" || action === "undo")
            tabAction(action);
        else if (action === "save")
            toggleSave();
        else if (action === "copyLink")
            copyLink();
        else if (action === "address")
            address.forceActiveFocus();
        else
            openPanel(action);
    }
    function wheel(step) {
        if (preview) {
            matchAction("previewMatch", step);
            return;
        }
        if (overlay) {
            sheet.wheel(step);
            return;
        }
        if (pageMode && !message && !busy && page.item && focusIndex < 0) {
            page.item.step(step);
            return;
        }
        const n = pageMode ? 6 : 6 + session.shortcuts.length + (session.shortcuts.length < Session.maxShortcuts() ? 1 : 0);
        focusIndex = focusIndex < 0 ? (step > 0 ? 0 : n - 1) : (focusIndex + step + n) % n;
    }
    function select() {
        if (editing) {
            enter();
            return;
        }
        if (overlay) {
            sheet.choose();
            return;
        }
        if (focusIndex < 0) {
            if (pageMode)
                openPanel("more");
            else
                address.forceActiveFocus();
            return;
        }
        if (focusIndex < 5)
            run(dock.actions[focusIndex]);
        else if (focusIndex === 5)
            address.forceActiveFocus();
        else if (focusIndex === session.shortcuts.length + 6)
            sheet.editShortcut(-1);
        else
            visit(session.shortcuts[focusIndex - 6].url);
    }
    function cycleTab(step) {
        if (session.tabs.length < 2)
            return;
        tabAction("switch", (session.active + step + session.tabs.length) % session.tabs.length);
    }
    Component.onCompleted: {
        session = shell.browserSession || Session.restore(shell.dataStore);
        activate();
        initialized = true;
    }
    Loader {
        id: profiles
        active: board.webEngine
        source: active ? "WebProfiles.qml" : ""
    }
    // Qt owns the platform clipboard. This has no visual or pointer surface.
    TextInput {
        id: copyBuffer
        visible: false
        Accessible.ignored: true
    }
    Keys.onEscapePressed: back()
    Keys.onBackPressed: back()
    Shortcut {
        sequence: "Ctrl+L"
        enabled: browser.visible && !browser.input.inputMethodComposing
        autoRepeat: false
        onActivated: {
            browser.input.forceActiveFocus();
            browser.input.selectAll();
        }
    }
    Shortcut {
        sequence: "Ctrl+T"
        enabled: browser.visible && !browser.editing && !browser.overlay && !browser.busy && !browser.input.inputMethodComposing
        autoRepeat: false
        onActivated: browser.tabAction("new")
    }
    Shortcut {
        sequence: "Ctrl+W"
        enabled: browser.visible && !browser.editing && !browser.overlay && !browser.busy && !browser.input.inputMethodComposing
        autoRepeat: false
        onActivated: browser.tabAction("close", browser.session.active)
    }
    Shortcut {
        sequence: "Ctrl+Shift+T"
        enabled: browser.visible && !browser.editing && !browser.overlay && !browser.busy && !browser.input.inputMethodComposing && !!browser.session.closed
        autoRepeat: false
        onActivated: browser.tabAction("undo")
    }
    Shortcut {
        sequence: "Ctrl+Tab"
        enabled: browser.visible && !browser.editing && !browser.overlay && !browser.busy && !browser.input.inputMethodComposing && browser.session.tabs.length > 1
        onActivated: browser.cycleTab(1)
    }
    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        enabled: browser.visible && !browser.editing && !browser.overlay && !browser.busy && !browser.input.inputMethodComposing && browser.session.tabs.length > 1
        onActivated: browser.cycleTab(-1)
    }
    StartPage {
        id: home
        enabled: !browser.overlay
        anchors.fill: parent
        visible: !browser.pageMode && !browser.editing
        owner: browser
        controlTop: addressBar.y
    }
    Loader {
        id: page
        objectName: "browserDocument"
        x: 0
        y: 76
        width: parent.width
        // The same Fabric host expands to fill an overlay. Keep the document
        // viewport stable so opening a sheet cannot reflow the reading position.
        height: Math.max(1, browser.restingDockY - y)
        enabled: !browser.overlay
        active: false
        visible: browser.pageMode && !browser.editing && !browser.message && !browser.busy
    }
    Binding {
        target: !board.webEngine ? page.item : null
        property: "ink"
        value: browser.ink
        when: !board.webEngine && !!page.item
    }
    Binding {
        target: !board.webEngine ? page.item : null
        property: "mutedInk"
        value: browser.muted
        when: !board.webEngine && !!page.item
    }
    Binding {
        target: !board.webEngine ? page.item : null
        property: "fontScale"
        value: browser.textScale
        when: !board.webEngine && !!page.item
    }
    Connections {
        target: page.item
        ignoreUnknownSignals: true
        function onNavigationStarted(address) {
            if (!browser.busy) {
                browser.going = -1;
                browser.restoring = false;
                browser.busy = true;
                browser.message = "";
            }
            browser.requested = address;
        }
        function onLoaded(address, title) {
            browser.arrived(address, title);
        }
        function onFailed(message) {
            if (browser.busy || !board.webEngine)
                browser.rejected(message);
        }
        function onFollow(address) {
            browser.visit(address);
        }
    }
    Rectangle {
        visible: browser.editing
        anchors.fill: parent
        color: browser.paper
    }
    AddressBar {
        id: addressBar
        enabled: !browser.overlay
        owner: browser
        actionInDock: dock.tronReady && (browser.editing || browser.busy || !!browser.message)
        x: browser.pad
        width: parent.width - 2 * x
        height: browser.editing ? 79 : browser.pageMode ? 62 : 88
        y: browser.editing ? 14 : browser.pageMode ? 7 : browser.restingDockY - height - 8
    }
    readonly property alias address: addressBar.field
    Column {
        visible: !browser.editing && (!!browser.message || browser.busy)
        width: parent.width - 64
        x: 32
        y: Math.max(90, (browser.restingDockY - height + 76) / 2)
        enabled: !browser.overlay
        spacing: 18
        Text {
            width: parent.width
            text: browser.busy ? "Loading…" : browser.message
            textFormat: Text.PlainText
            color: browser.ink
            font.pixelSize: 25 * browser.textScale
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            Accessible.role: Accessible.StaticText
        }
        Rectangle {
            width: parent.width
            height: 5
            color: browser.edge
            visible: browser.busy
            Accessible.role: Accessible.ProgressBar
            Accessible.name: "Loading page"
            Rectangle {
                width: parent.width / 3
                height: parent.height
                color: browser.actionInk
                anchors.horizontalCenter: parent.horizontalCenter
            }
        }
        TronButton {
            objectName: "legacyRecovery"
            visible: !dock.tronReady
            anchors.horizontalCenter: parent.horizontalCenter
            width: 204
            height: 76
            primary: true
            label: browser.busy ? "Stop" : "Try again"
            onClicked: browser.run(browser.busy ? "stop" : "reload")
        }
    }
    BrowserDock {
        id: dock
        onLayoutChanged: ++browser.searchRevision
        owner: browser
        z: dock.editActions ? 1 : 0
        x: dock.sheetMode ? 0 : dock.editActions ? 20 : Math.min(browser.pad, Math.max(0, (parent.width - 220) / 2))
        y: dock.sheetMode ? 0 : dock.editActions ? parent.height - height - 16 : browser.showEditorControls ? addressBar.y + addressBar.height + 12 : browser.restingDockY
        width: dock.sheetMode ? parent.width : parent.width - 2 * x
        height: dock.sheetMode ? parent.height : dock.editActions ? 128 : browser.showEditorControls ? 64 : 88
        visible: browser.showDock || browser.showEditorControls || dock.sheetMode || dock.editActions
    }
    BrowserSheet {
        id: sheet
        anchors.fill: parent
        owner: browser
    }
    Rectangle {
        visible: !!browser.notification
        color: "#112d36"
        radius: 18
        width: Math.min(browser.width - 28, info.implicitWidth + 36)
        height: info.height + 24
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(4, browser.height - height - 12)
        Text {
            id: info
            anchors.centerIn: parent
            width: parent.width - 36
            text: browser.notification
            color: "#f5ffff"
            font.pixelSize: 19
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
