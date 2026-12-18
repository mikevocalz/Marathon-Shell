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
    readonly property var input: editor._editor ?? editor
    property int anchor: 0
    property int caret: 0
    readonly property var appearance: Qt.styleHints
    readonly property bool eligible: !!bridge && browser.editingAddress && editor.activeFocus && width >= 220 && height >= 44
    signal accepted
    signal submitted(string text)

    visible: !!host && !!controller && eligible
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
        model.submitKind = !input || reviewing ? 0 : Logic.isWebUrl(input) || Logic.looksLikeAddress(input) ? 2 : 1;
        model.revision = ++revision;
        model.dark = root.appearance.colorScheme === Qt.ColorScheme.Dark;
        if ((!model.matchCount && !model.submitKind) || !bridge.updateSearch(host, model))
            reset();
        else
            semantics.snapshot = model;
    }

    function browserAction(name, version) {
        perform(name, version, 1);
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
    onBridgeChanged: reset()
    onWidthChanged: if (eligible && controller)
        sync()
    onHeightChanged: if (eligible && controller)
        sync()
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
