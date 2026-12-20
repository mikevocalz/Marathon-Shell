pragma ComponentBehavior: Bound
import QtQuick
import "StartLayout.js" as Layout
import "../BrowserLogic.js" as Logic

Item {
    id: root

    required property var browser
    required property var editor
    required property var bridge
    property var controller: null
    property var host: null
    // Fabric removes its children while the Quick item still owns them.
    // Waiting for QObject child cleanup leaves the visual parent detached.
    Component.onDestruction: {
        if (host && bridge && typeof bridge.releaseSearch === "function")
            bridge.releaseSearch(host);
    }
    property bool assigning: false
    property int revision: 0
    property bool reviewing: false
    property string original: ""
    readonly property var input: editor._editor ?? editor
    property int anchor: 0
    property int caret: 0
    property bool panelOpen: false
    property string panelTitle: "Menu"
    property var panelRows: []
    property int panelFocus: -1
    readonly property string panelJson: panelOpen ? JSON.stringify({
        title: String(panelTitle).slice(0, 96),
        rows: panelRows.slice(0, 32).map((row, index) => ({
                    label: String(row.label || "").slice(0, 96),
                    detail: String(row.detail || "").slice(0, 192),
                    tabId: row.tabId,
                    selected: !!row.selected || index === panelFocus,
                    removeLabel: String(row.removeLabel || "").slice(0, 128),
                    disabled: !!row.disabled
                }))
    }) : ""
    property bool panelActive: false
    readonly property var appearance: Qt.styleHints
    readonly property bool eligible: !!bridge && !panelOpen && browser.editingAddress && editor.activeFocus && width >= 220 && height >= 44
    // The same runtime serves the local start page, address editor and recovery.
    property bool allowStart: false
    readonly property var startTarget: {
        const tab = browser.currentTab;
        if (!allowStart || !bridge || browser.editingAddress || width < 320 || height !== 260 || !tab || tab.url !== "about:blank" || tab.isLoading || tab.loadError || tab.isCrashed)
            return null;
        return {
            tabId: tab.tabId,
            tabCount: browser.tabs.count,
            x: root.x,
            y: root.y,
            width: width,
            privateMode: browser.isPrivateMode,
            dark: appearance.colorScheme === Qt.ColorScheme.Dark
        };
    }
    property var displayedStart: null
    readonly property bool starting: !!startTarget && displayedStart === startTarget
    signal startAction(string action)
    onStartTargetChanged: {
        displayedStart = null;
        startFocus = 0;
        if (startTarget)
            Qt.callLater(showStart);
    }
    property int startFocus: 0
    function syncStartFocus() {
        if (starting)
            showStart(true);
    }
    function showStart(refreshFocus = false) {
        if (!startTarget || (starting && !refreshFocus))
            return;
        if (!host)
            host = bridge.mountSearch(root);
        const target = startTarget;
        if (host && target && bridge.updateSearch(host, {
            start: true,
            startFocus: root.startFocus,
            tabCount: target.tabCount,
            dark: target.dark,
            revision: ++revision,
            recoveryKind: 0,
            matchCount: 0,
            matchPosition: 0,
            submitKind: 0,
            switchTab: false,
            panelJson: ""
        }))
            displayedStart = target;
        else
            displayedStart = null;
    }
    property bool allowRecovery: false
    readonly property var recovery: {
        const tab = browser.currentTab;
        if (!allowRecovery || !bridge || browser.editingAddress || width < 220 || height < 44 || !tab || tab.isLoading || (!tab.loadError && !tab.isCrashed))
            return null;
        // A changed destination invalidates queued taps even when the label is unchanged.
        return {
            tabId: tab.tabId,
            url: tab.url,
            failed: tab.failedUrl,
            kind: tab.loadError ? 1 : 2,
            dark: root.appearance.colorScheme === Qt.ColorScheme.Dark,
            width: root.width,
            height: root.height
        };
    }
    property var displayedRecovery: null
    readonly property bool recovering: !!recovery && displayedRecovery === recovery
    signal recover(int tabId)
    signal accepted
    signal submitted(string text)
    signal panelAction(string action)
    signal panelRemove(int rowIndex)
    signal panelDismissed

    visible: !!host && (panelActive || starting || recovering || (!!controller && eligible))
    enabled: visible

    // Fabric observes pointer events at the window. Keep the same press
    // from reaching the dismissal layer while the JS action is queued.
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        Accessible.ignored: true
    }

    Keys.onPressed: event => {
        if (event.modifiers !== Qt.NoModifier || input.inputMethodComposing || !semantics.snapshot?.matchCount)
            return;
        if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
            event.accepted = true;
            perform("previewMatch", revision, event.key === Qt.Key_Up ? -1 : 1);
        } else if (event.key === Qt.Key_Escape && reviewing) {
            event.accepted = true;
            browserAction("cancelMatch", revision);
        }
    }

    // Fabric owns every visual and pointer target. Mirror only semantics and
    // keyboard traversal for the native Qt screen reader.
    Repeater {
        model: root.starting ? Layout.startLayout(root.width, root.startTarget.tabCount) : []
        delegate: Item {
            required property int index
            required property var modelData
            objectName: "startAction_" + modelData.action
            x: modelData.left
            y: modelData.top
            width: modelData.width
            height: modelData.height
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: modelData.label
            function trigger() {
                if (visible && enabled && root.starting)
                    root.browserAction(modelData.action, root.revision);
            }
            Accessible.onPressAction: trigger()
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    event.accepted = true;
                    if (!event.isAutoRepeat)
                        trigger();
                }
            }
            onActiveFocusChanged: {
                if (!root.starting)
                    return;
                if (activeFocus)
                    root.startFocus = index + 1;
                else if (root.startFocus === index + 1)
                    root.startFocus = 0;
                Qt.callLater(root.syncStartFocus);
            }
        }
    }
    SearchAccessibility {
        id: semantics
        anchors.fill: parent
        snapshot: null
        onInvoked: (action, version) => root.browserAction(action, version)
    }

    Item {
        objectName: "searchAction_recover"
        anchors.fill: parent
        visible: root.recovering
        Accessible.role: Accessible.Button
        Accessible.name: root.recovery?.kind === 2 ? qsTr("Reload") : qsTr("Try again")
        Accessible.onPressAction: if (visible && enabled)
            root.browserAction("recoverPage", root.revision)
    }

    // The target Qt/React host does not yet expose Fabric accessibility.
    // Mirror only the mounted NYC-Tron panel semantics: no visuals, pointer
    // handlers or duplicate business logic live in this native tree.
    Item {
        objectName: "panelA11yClose"
        visible: root.panelActive
        enabled: visible
        x: Math.max(0, root.width - width)
        width: 56
        height: 56
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Close")
        Accessible.onPressAction: if (visible && enabled)
            root.browserAction("panelClose", root.revision)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                event.accepted = true;
                if (!event.isAutoRepeat)
                    root.browserAction("panelClose", root.revision);
            }
        }
    }
    Repeater {
        model: root.panelActive ? root.panelRows.slice(0, 32) : []
        delegate: Item {
            id: panelSemantics

            required property int index
            required property var modelData
            readonly property bool removable: !!modelData.removeLabel
            objectName: "panelA11yRow_" + index
            x: 16
            y: 64 + index * 48
            width: Math.max(44, root.width - 32 - (removable ? 48 : 0))
            height: 48
            enabled: !modelData.disabled
            activeFocusOnTab: enabled
            Accessible.role: Accessible.Button
            Accessible.selected: !!modelData.selected || index === root.panelFocus
            Accessible.name: String(modelData.label || "") + (modelData.detail ? ", " + modelData.detail : "")
            Accessible.onPressAction: if (visible && enabled && root.panelActive)
                root.browserAction("panelPick:" + index, root.revision)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    event.accepted = true;
                    if (!event.isAutoRepeat)
                        root.browserAction("panelPick:" + index, root.revision);
                }
            }
            onActiveFocusChanged: if (activeFocus && root.panelActive)
                root.panelFocus = index
            Item {
                objectName: "panelA11yRemove_" + panelSemantics.index
                visible: panelSemantics.removable
                enabled: visible
                x: panelSemantics.width
                width: 48
                height: 48
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: String(panelSemantics.modelData.removeLabel || qsTr("Remove"))
                Accessible.onPressAction: if (visible && enabled && root.panelActive)
                    root.browserAction("panelRemove:" + panelSemantics.index, root.revision)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        event.accepted = true;
                        if (!event.isAutoRepeat)
                            root.browserAction("panelRemove:" + panelSemantics.index, root.revision);
                    }
                }
            }
        }
    }

    Shortcut {
        sequence: "Ctrl+R"
        enabled: root.visible && root.enabled && root.recovering
        autoRepeat: false
        onActivated: root.browserAction("recoverPage", root.revision)
    }

    onRecoveryChanged: {
        displayedRecovery = null;
        if (recovery)
            Qt.callLater(showRecovery);
    }

    function showRecovery() {
        if (!recovery || recovering)
            return;
        if (!host)
            host = bridge.mountSearch(root);
        const target = recovery;
        if (host && target && bridge.updateSearch(host, {
            recoveryKind: target.kind,
            dark: target.dark,
            revision: ++revision,
            matchCount: 0,
            matchPosition: 0,
            submitKind: 0,
            switchTab: false,
            panelJson: ""
        }))
            displayedRecovery = target;
    }

    function reset() {
        semantics.snapshot = null;
        ++revision;
        controller = null;
        if (reviewing) {
            reviewing = false;
            restoreDraft();
        }
        original = "";
    }

    function restoreDraft() {
        assign(original);
        input.select(anchor, caret);
    }

    function assign(value) {
        assigning = true;
        editor.text = value;
        assigning = false;
    }

    function refresh() {
        if (assigning)
            return;
        reviewing = false;
        reset();
        if (!eligible)
            return;
        original = editor.text;
        const untouched = original === browser.currentTab?.url;
        const next = Logic.matchController(browser, untouched ? "" : original, original);
        if (!next.snapshot().matchCount && !original.trim())
            return;
        if (!host)
            host = bridge.mountSearch(root);
        if (host) {
            controller = next;
            sync();
        }
    }

    function sync() {
        if (!host || !controller)
            return;
        const model = controller.snapshot();
        const input = original.trim();
        model.recoveryKind = 0;
        model.submitKind = !input || reviewing ? 0 : Logic.isWebUrl(input) || Logic.looksLikeAddress(input) ? 2 : 1;
        model.revision = ++revision;
        model.dark = root.appearance.colorScheme === Qt.ColorScheme.Dark;
        model.panelJson = "";
        if ((!model.matchCount && !model.submitKind) || !bridge.updateSearch(host, model))
            reset();
        else
            semantics.snapshot = model;
    }

    function browserAction(name, version) {
        if (panelOpen || panelActive) {
            if (!panelOpen || !panelActive || !visible || !enabled || version !== revision)
                return;
            if (name === "panelClose") {
                panelDismissed();
                return;
            }
            const match = /^panel(Pick|Remove):(\d+)$/.exec(name);
            const index = Number((match || [])[2]);
            if (!Number.isInteger(index) || index < 0 || index >= 32 || index >= panelRows.length || panelRows[index].disabled)
                return;
            if (match[1] === "Remove") {
                const row = panelRows[index];
                if (row.removeLabel)
                    panelRemove(index);
                return;
            }
            panelAction(panelRows[index].action);
            return;
        }
        if (starting) {
            if (visible && enabled && version === revision && Layout.startLayout(width, startTarget.tabCount).some(item => item.action === name))
                startAction(name);
            return;
        }
        if (name === "recoverPage") {
            if (!visible || !enabled || !recovering || version !== revision)
                return;
            const tabId = recovery.tabId;
            displayedRecovery = null;
            ++revision;
            recover(tabId);
            return;
        }
        perform(name, version, 1);
    }

    function syncPanel() {
        const content = panelJson;
        if (!host && content && bridge)
            host = bridge.mountSearch(root);
        if (!host || !bridge) {
            panelActive = false;
            if (panelOpen)
                panelDismissed();
            return;
        }
        const shown = !!content;
        const ok = bridge.updateSearch(host, {
            start: false,
            startFocus: 0,
            tabCount: browser.tabs.count,
            dark: appearance.colorScheme === Qt.ColorScheme.Dark,
            revision: ++revision,
            recoveryKind: 0,
            matchCount: 0,
            matchPosition: 0,
            submitKind: 0,
            switchTab: false,
            panelJson: content
        });
        panelActive = shown && ok;
        if (shown && !ok)
            panelDismissed();
    }

    function perform(name, version, step) {
        if (!visible || !eligible || !controller || version !== revision || input.inputMethodComposing)
            return;
        if (name === "submitAddress") {
            if (reviewing || !semantics.snapshot?.submitKind || original !== editor.text)
                return;
            const input = original;
            reset();
            submitted(input);
            return;
        }
        if (name !== "previewMatch" && name !== "cancelMatch" && !(name === "acceptMatch" && reviewing))
            return;
        if ((name === "previewMatch" && !semantics.snapshot?.matchCount) || (name === "cancelMatch" && !reviewing))
            return;
        const current = controller;
        if (!reviewing) {
            caret = input.cursorPosition;
            anchor = input.selectionStart === caret ? input.selectionEnd : input.selectionStart;
        }
        const text = current.dispatch(name, step);
        if (text === null) {
            reviewing = false;
            reset();
            accepted();
            return;
        }
        reviewing = current.snapshot().matchPosition > 0;
        if (reviewing) {
            assign(text);
            input.cursorPosition = 0;
        } else {
            restoreDraft();
        }
        sync();
    }

    onEligibleChanged: {
        if (!eligible)
            reset();
        else
            Qt.callLater(refreshIfNeeded);
    }
    function refreshIfNeeded() {
        if (eligible && !controller)
            refresh();
    }
    onBridgeChanged: {
        panelOpen = false;
        panelActive = false;
        displayedStart = null;
        displayedRecovery = null;
        reset();
    }
    onPanelJsonChanged: syncPanel()
    onPanelOpenChanged: if (!panelOpen)
        panelFocus = -1
    // A nested sheet or a paged model must not inherit the keyboard selection
    // index from the rows it replaced.
    onPanelRowsChanged: panelFocus = -1
    onWidthChanged: {
        if (panelActive)
            syncPanel();
        else if (eligible && controller)
            sync();
    }
    onHeightChanged: {
        if (panelActive)
            syncPanel();
        else if (eligible && controller)
            sync();
    }
    Connections {
        target: root.editor
        function onTextChanged() {
            if (root.browser.editingAddress)
                root.refresh();
        }
        function onActiveFocusChanged() {
            if (!root.editor.activeFocus && root.controller)
                root.reset();
        }
    }
    Connections {
        target: root.browser
        function onCurrentTabIndexChanged() {
            root.panelOpen = false;
            root.reset();
        }
        function onIsPrivateModeChanged() {
            root.panelOpen = false;
            root.reviewing = false;
            root.original = "";
            if (root.browser.editingAddress)
                root.assign("");
            root.reset();
        }
    }
    Connections {
        target: Qt.styleHints
        ignoreUnknownSignals: true
        function onColorSchemeChanged() {
            if (root.panelActive)
                root.syncPanel();
            else
                root.sync();
        }
    }
}
