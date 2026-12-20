import QtQuick
import QtWebEngine
import "../../BrowserLogic.js" as Logic

Window {
    id: host
    width: 390
    height: 700
    visible: true
    property int activeTab: 0
    property int loaded: 0
    property int navigations: 0
    readonly property var rows: [
        {
            tabId: 7,
            title: "Start",
            url: "https://start.invalid/"
        },
        {
            tabId: 11,
            title: "Notes",
            url: "https://notes.invalid/"
        }
    ]
    readonly property var currentTab: rows[activeTab]
    readonly property var tabs: ({
            count: rows.length,
            get: i => rows[i]
        })
    readonly property var bookmarks: [rows[1]]
    readonly property var history: []
    property bool isPrivateMode: false
    readonly property string searchEngineName: "Local"
    readonly property var archivedTabs: []
    function indexOfTab(id) {
        return rows.findIndex(t => t.tabId === id);
    }
    function switchToTab(id) {
        activeTab = rows.findIndex(t => t.tabId === id);
    }
    function navigateTo(url) {
        ++navigations;
    }
    function fail(reason) {
        console.error(reason);
        Qt.exit(1);
    }
    WebEngineView {
        id: article
        anchors.fill: parent
        visible: host.activeTab === 1
        profile: WebEngineProfile {
            offTheRecord: true
        }
        Component.onCompleted: loadHtml("<body style='height:4000px'><input id='draft'></body>", host.rows[1].url)
        onLoadingChanged: request => {
            if (request.status === WebEngineView.LoadFailedStatus)
                host.fail("Local document load failed");
            if (request.status !== WebEngineView.LoadSucceededStatus)
                return;
            ++host.loaded;
            runJavaScript("document.getElementById('draft').value='keep me'; window.scrollTo(0,900); window.scrollY", y => {
                if (y !== 900)
                    return host.fail("Initial scroll failed");
                const controller = Logic.matchController(host, "notes");
                controller.dispatch("previewMatch");
                if (!controller.snapshot().switchTab || controller.dispatch("acceptMatch") !== null)
                    return host.fail("Search failed to select existing tab");
                host.activeTab = 0;
                const first = Logic.addressRows(host, "notes")[0];
                if (!first || first.kind !== "tab" || !Logic.selectLocalRow(host, first))
                    return host.fail("Address editor failed to select existing tab");
                verifyState.start();
            });
        }
    }
    Timer {
        id: verifyState
        interval: 300
        onTriggered: article.runJavaScript("JSON.stringify([document.getElementById('draft').value,window.scrollY])", result => {
            if (host.activeTab !== 1 || host.tabs.count !== 2 || host.loaded !== 1 || host.navigations || result !== JSON.stringify(["keep me", 900]))
                return host.fail("Local search lost the draft, scroll position or tab identity");
            console.log("PASS: local search switched without reloading or losing draft and scroll");
            Qt.exit(0);
        })
    }
}
