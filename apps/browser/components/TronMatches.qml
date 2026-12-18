pragma ComponentBehavior: Bound
import QtQuick
import "../BrowserLogic.js" as Logic

Item {
    id: root

    required property var browser
    required property var editor
    required property var bridge
    property var controller: null
    property var host: null
    property bool assigning: false
    property int revision: 0
    property bool reviewing: false
    property string original: ""
    readonly property var appearance: Qt.styleHints
    readonly property bool eligible: !!bridge && browser.editingAddress && editor.activeFocus && width >= 220 && height >= 44
    signal accepted
    signal submitted(string text)

    visible: !!host && !!controller && eligible
    enabled: visible

    SearchAccessibility {
        id: semantics
        anchors.fill: parent
        snapshot: null
        onInvoked: (action, version) => root.browserAction(action, version)
    }

    function reset() {
        semantics.snapshot = null;
        ++revision;
        controller = null;
        if (reviewing) {
            reviewing = false;
            assign(original);
        }
        original = "";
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
        model.submitKind = !input || reviewing ? 0 : Logic.isWebUrl(input) || Logic.looksLikeAddress(input) ? 2 : 1;
        model.revision = ++revision;
        model.dark = root.appearance.colorScheme === Qt.ColorScheme.Dark;
        if ((!model.matchCount && !model.submitKind) || !bridge.updateSearch(host, model))
            reset();
        else
            semantics.snapshot = model;
    }

    function browserAction(name, version) {
        if (!visible || !eligible || !controller || version !== revision)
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
        const text = current.dispatch(name);
        if (text === null) {
            reviewing = false;
            reset();
            accepted();
            return;
        }
        reviewing = current.snapshot().matchPosition > 0;
        assign(text);
        editor.cursorPosition = reviewing ? 0 : text.length;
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
    onBridgeChanged: reset()
    Connections {
        target: root.editor
        function onTextChanged() {
            root.refresh();
        }
        function onActiveFocusChanged() {
            if (!root.editor.activeFocus)
                root.reset();
        }
    }
    Connections {
        target: root.browser
        function onCurrentTabIndexChanged() {
            root.reset();
        }
        function onIsPrivateModeChanged() {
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
            root.sync();
        }
    }
}
