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
    readonly property bool eligible: !!bridge && browser.editingAddress && !browser.isPrivateMode && width >= 220 && height >= 44
    signal accepted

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
        if (!eligible || !editor.text.trim() || editor.text === browser.currentTab?.url)
            return;
        original = editor.text;
        const next = Logic.matchController(browser, original);
        if (!next.snapshot().matchCount)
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
        model.revision = ++revision;
        model.dark = root.appearance.colorScheme === Qt.ColorScheme.Dark;
        if (!model.matchCount || !bridge.updateSearch(host, model))
            reset();
        else
            semantics.snapshot = model;
    }

    function browserAction(name, version) {
        if (!visible || !eligible || !controller || version !== revision)
            return;
        if (name !== "previewMatch" && name !== "cancelMatch" && !(name === "acceptMatch" && reviewing))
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

    onEligibleChanged: if (!eligible)
        reset()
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
