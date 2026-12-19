pragma ComponentBehavior: Bound
import QtQuick
import "../BrowserLogic.js" as Logic

QtObject {
    id: root

    required property var browser
    property var pending: ({})
    // The grab URL stays valid only while we hold its result.
    property var images: ({})
    readonly property var publicTab: eligible(browser.currentTab) ? browser.currentTab : null
    readonly property string title: publicTab?.title ?? ""
    readonly property string origin: publicTab ? publicTab.url.split("/").slice(0, 3).join("/") : ""
    readonly property string thumbnail: publicTab?.thumbnail ?? ""

    function eligible(tab) {
        return !!tab && !browser.isPrivateMode && !tab.isLoading && !tab.isCrashed && !tab.loadError && Logic.canPreview(tab.url) && !/[?#]/.test(tab.url);
    }

    function reset() {
        pending = {};
        images = {};
    }

    function discard(tabId) {
        delete pending[tabId];
        delete images[tabId];
        const i = browser.indexOfTab(tabId);
        if (i >= 0 && browser.tabs.get(i).thumbnail)
            browser.tabs.setProperty(i, "thumbnail", "");
    }

    function begin(tabId) {
        const tab = publicTab;
        if (!tab || tab.tabId !== tabId)
            return null;
        const url = tab.url;
        const request = {};
        pending[tabId] = request;
        // A previous profile can reuse this ID and even the same URL.
        return function (grab) {
            if (root.pending[tabId] !== request)
                return;
            delete root.pending[tabId];
            const i = root.browser.indexOfTab(tabId);
            const row = i < 0 ? null : root.browser.tabs.get(i);
            if (!grab || !root.eligible(row) || row.url !== url)
                return;
            root.images[tabId] = grab;
            root.browser.tabs.setProperty(i, "thumbnail", grab.url.toString());
        };
    }
}
