pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0
import Nemo.Configuration 1.0
import "BrowserLogic.js" as Logic
import "components"
import "pages"
import "cover"

ApplicationWindow {
    id: app

    // A cold shell launch supplies these context properties. Tests and
    // embedded hosts can override them explicitly.
    property string route: typeof MARATHON_APP_ROUTE !== "undefined" ? MARATHON_APP_ROUTE : ""
    property var routeParams: typeof MARATHON_APP_ROUTE_PARAMS !== "undefined" ? MARATHON_APP_ROUTE_PARAMS : ""

    property var bookmarkStore: ConfigurationValue {
        key: "/apps/browser/bookmarks"
        defaultValue: "[]"
    }
    property var historyStore: ConfigurationValue {
        key: "/apps/browser/history"
        defaultValue: "[]"
    }
    property var tabStore: ConfigurationValue {
        key: "/apps/browser/tabs"
        defaultValue: "[]"
    }
    property var closedStore: ConfigurationValue {
        key: "/apps/browser/recentlyClosed"
        defaultValue: "[]"
    }
    property var archiveStore: ConfigurationValue {
        key: "/apps/browser/archivedTabs"
        defaultValue: "[]"
    }
    property var engineStore: ConfigurationValue {
        key: "/apps/browser/searchEngine"
        defaultValue: "DuckDuckGo"
    }
    property var engineUrlStore: ConfigurationValue {
        key: "/apps/browser/searchEngineUrl"
        defaultValue: "https://duckduckgo.com/?q="
    }
    property var homepageStore: ConfigurationValue {
        key: "/apps/browser/homepage"
        defaultValue: "https://duckduckgo.com"
    }
    property var maxTabsStore: ConfigurationValue {
        key: "/apps/browser/maxTabs"
        defaultValue: 12
    }
    property var imported: ConfigurationValue {
        key: "/apps/browser/legacyImported"
        defaultValue: false
    }
    // The MarathonUI app kept its data in the shell's settings store.
    property var legacySettings: typeof Settings !== "undefined" ? Settings : null
    property var permissions: typeof Permissions !== "undefined" ? Permissions : null

    // Tests swap in a stub; WebEngine needs a GPU context.
    property url webLayerSource: Qt.resolvedUrl("components/WebLayer.qml")
    property var webLayer: null

    readonly property alias tabs: tabsModel
    property int currentTabIndex: 0
    property int nextTabId: 1
    readonly property var currentTab: currentTabIndex >= 0 && currentTabIndex < tabs.count ? tabs.get(currentTabIndex) : null
    readonly property int maxTabs: parseInt(maxTabsStore.value) > 0 ? parseInt(maxTabsStore.value) : 12
    readonly property var bookmarks: Logic.parseList(bookmarkStore.value)
    readonly property var history: Logic.parseList(historyStore.value)
    readonly property var recentlyClosed: Logic.closedTabs(closedStore.value)
    readonly property var archivedTabs: Logic.archivedTabs(archiveStore.value)
    function canArchiveCurrentTab() {
        return Logic.archivableTab(currentTab, isPrivateMode);
    }
    readonly property string searchEngineName: engineStore.value
    readonly property string searchEngineUrl: engineUrlStore.value
    readonly property string homepageUrl: homepageStore.value
    readonly property bool canCopyCurrentLink: !isPrivateMode && currentTab !== null && Logic.canPreview(currentTab.url)
    property bool isPrivateMode: false
    property bool editingAddress: false
    property bool updatingTabUrl: false
    readonly property alias previews: previewStore

    TabPreviews {
        id: previewStore
        browser: app
    }

    signal addressRequested

    function importLegacy() {
        if (imported.value || !legacySettings || !permissions || !permissions.hasPermission(appId, "storage"))
            return;
        const oldBookmarks = Logic.parseList(legacySettings.get("browser/bookmarks", "[]"));
        let nextBookmarks = bookmarks;
        for (const b of oldBookmarks)
            nextBookmarks = Logic.addBookmark(nextBookmarks, b.url, b.title, b.timestamp);
        bookmarkStore.value = JSON.stringify(nextBookmarks);
        const known = history.map(h => h.url);
        historyStore.value = JSON.stringify(history.concat(Logic.parseList(legacySettings.get("browser/history", "[]")).filter(h => known.indexOf(h.url) === -1)).slice(0, 100));
        if (Logic.parseList(tabStore.value).length === 0)
            tabStore.value = legacySettings.get("browser/tabs", "[]");
        engineStore.value = legacySettings.get("browser/searchEngine", engineStore.value);
        engineUrlStore.value = legacySettings.get("browser/searchEngineUrl", engineUrlStore.value);
        homepageStore.value = legacySettings.get("browser/homepage", homepageStore.value);
        maxTabsStore.value = parseInt(legacySettings.get("browser/maxTabs", maxTabsStore.value));
        imported.value = true;
    }

    function restoreTabs() {
        previews.reset();
        const rows = Logic.restoreTabs(tabStore.value, homepageUrl);
        tabs.clear();
        for (const row of rows)
            tabs.append(row);
        nextTabId = Logic.nextTabId(rows);
        currentTabIndex = 0;
    }

    function saveTabs() {
        if (isPrivateMode)
            return;
        const rows = [];
        for (let i = 0; i < tabs.count; i++)
            rows.push(tabs.get(i));
        tabStore.value = Logic.saveTabs(rows);
    }

    function createNewTab(url, focusAddress) {
        if (tabs.count >= maxTabs) {
            Notices.show(qsTr("You can have up to %1 tabs open. Close one to open another.").arg(maxTabs));
            return -1;
        }
        const id = nextTabId++;
        tabs.append(Logic.tabRow(id, url || homepageUrl, "", true));
        saveTabs();
        currentTabIndex = tabs.count - 1;
        if (focusAddress !== false)
            addressRequested();
        return id;
    }

    function indexOfTab(tabId) {
        for (let i = 0; i < tabs.count; i++) {
            if (tabs.get(i).tabId === tabId)
                return i;
        }
        return -1;
    }

    readonly property string closedUrl: recentlyClosed.length ? recentlyClosed[0].url : ""
    function reopenClosed(index) {
        if (isPrivateMode || index < 0 || index >= recentlyClosed.length)
            return false;
        const row = recentlyClosed[index];
        if (createNewTab(row.url, false) < 0)
            return false;
        closedStore.value = JSON.stringify(Logic.removeClosed(recentlyClosed, index));
        return true;
    }
    function reopenTab() {
        return reopenClosed(0);
    }

    function restoreArchived(index) {
        if (isPrivateMode || index < 0 || index >= archivedTabs.length)
            return false;
        const row = archivedTabs[index];
        if (createNewTab(row.url, false) < 0)
            return false;
        archiveStore.value = JSON.stringify(Logic.removeArchived(archivedTabs, index));
        return true;
    }

    function archiveCurrentTab() {
        if (!canArchiveCurrentTab())
            return false;
        archiveStore.value = JSON.stringify(Logic.rememberArchived(archivedTabs, currentTab, Date.now()));
        closeTab(currentTab.tabId, false);
        return true;
    }

    function closeTab(tabId, remember) {
        const i = indexOfTab(tabId);
        if (i < 0)
            return;
        if (!isPrivateMode && remember !== false)
            closedStore.value = JSON.stringify(Logic.rememberClosed(recentlyClosed, tabs.get(i), Date.now()));
        if (webLayer)
            webLayer.discard(i);
        previews.discard(tabId);
        tabs.remove(i);
        if (tabs.count === 0) {
            createNewTab(undefined, false);
            return;
        }
        if (i < currentTabIndex || currentTabIndex >= tabs.count)
            currentTabIndex--;
        saveTabs();
    }

    function closeAllTabs() {
        let closed = recentlyClosed;
        if (!isPrivateMode) {
            for (let i = tabs.count - 1; i >= 0; --i)
                closed = Logic.rememberClosed(closed, tabs.get(i), Date.now() + i);
            closedStore.value = JSON.stringify(closed);
        }
        for (let i = 0; webLayer && i < tabs.count; i++)
            webLayer.discard(i);
        previews.reset();
        tabs.clear();
        createNewTab(undefined, false);
    }

    function switchToTab(tabId) {
        const i = indexOfTab(tabId);
        if (i >= 0)
            currentTabIndex = i;
    }

    function toggleCurrentTabPinned() {
        if (isPrivateMode || !currentTab || !Logic.canPreview(currentTab.url))
            return false;
        tabs.setProperty(currentTabIndex, "isPinned", currentTab.isPinned !== true);
        saveTabs();
        return true;
    }

    function setPrivateMode(enabled) {
        if (isPrivateMode === enabled)
            return;
        const wasPrivate = isPrivateMode;
        if (enabled)
            saveTabs();
        previews.reset();
        tabs.clear();
        nextTabId = 1;
        currentTabIndex = 0;
        isPrivateMode = enabled;
        // Reusing an off-the-record profile across separate private sessions
        // must not reuse its in-memory cookies or cache.
        if (webLayer && (enabled || wasPrivate))
            webLayer.clearPrivateData();
        if (!enabled)
            restoreTabs();
        if (tabs.count === 0)
            createNewTab(homepageUrl, false);
    }

    function navigateTo(text) {
        const target = Logic.resolveInput(text, searchEngineUrl);
        if (!target.url) {
            if (target.error)
                Notices.show(target.error);
            return;
        }
        if (!currentTab)
            return;
        previews.discard(currentTab.tabId);
        updatingTabUrl = true;
        tabs.setProperty(currentTabIndex, "url", target.url);
        tabs.setProperty(currentTabIndex, "isLoading", target.url !== "about:blank");
        tabs.setProperty(currentTabIndex, "loadProgress", target.url === "about:blank" ? 0 : 10);
        tabs.setProperty(currentTabIndex, "isNewTab", false);
        updatingTabUrl = false;
    }

    function openExternalRoute(route, params) {
        const url = Logic.routedHttpUrl(route, params);
        if (!url)
            return false;
        navigateTo(url);
        activate();
        return true;
    }

    function goBack() {
        if (webLayer)
            webLayer.goBack();
    }

    function goForward() {
        if (webLayer)
            webLayer.goForward();
    }

    function reloadOrStop() {
        if (webLayer)
            webLayer.reloadOrStop();
    }

    function toggleBookmark() {
        if (isPrivateMode) {
            Notices.show(qsTr("Bookmarks are off in private browsing"));
            return;
        }
        if (!currentTab || Logic.schemeBadge(currentTab.url) === "none")
            return;
        if (Logic.isBookmarked(bookmarks, currentTab.url))
            removeBookmark(currentTab.url);
        else
            bookmarkStore.value = JSON.stringify(Logic.addBookmark(bookmarks, currentTab.url, currentTab.title, Date.now()));
    }

    function removeBookmark(url) {
        bookmarkStore.value = JSON.stringify(Logic.removeBookmark(bookmarks, url));
    }

    function addToHistory(url, title) {
        if (!isPrivateMode)
            historyStore.value = JSON.stringify(Logic.addHistory(history, url, title, Date.now()));
    }

    function retitleHistory(url, title) {
        if (isPrivateMode)
            return;
        const next = Logic.retitleHistory(history, url, title);
        if (next !== history)
            historyStore.value = JSON.stringify(next);
    }

    function removeHistory(url) {
        closedStore.value = JSON.stringify(Logic.forgetClosedUrl(recentlyClosed, url));
        archiveStore.value = JSON.stringify(Logic.forgetArchivedUrl(archivedTabs, url));
        historyStore.value = JSON.stringify(Logic.removeHistory(history, url));
    }

    function clearHistory() {
        closedStore.value = "[]";
        archiveStore.value = "[]";
        historyStore.value = "[]";
    }

    function clearSiteData() {
        if (webLayer && webLayer.clearSiteData())
            Notices.show(qsTr("Cookies and cache cleared"));
        else
            Notices.show(qsTr("Couldn't clear cookies. Try again."));
    }

    function copyCurrentLink() {
        if (!canCopyCurrentLink)
            return false;
        Clipboard.text = currentTab.url;
        Notices.show(qsTr("Link copied"));
        return true;
    }

    function setSearchEngine(name, url) {
        engineStore.value = name;
        engineUrlStore.value = url;
    }

    function setHomepage(url) {
        homepageStore.value = url;
    }

    function handleBack() {
        if (pageStack.depth > 1) {
            pageStack.pop();
            return true;
        }
        const page = pageStack.currentPage as MainPage;
        if (page && page.closeOverlays && page.closeOverlays())
            return true;
        if (currentTab && currentTab.canGoBack) {
            goBack();
            return true;
        }
        minimizeRequested();
        return true;
    }

    function handleForward() {
        if (!currentTab || !currentTab.canGoForward)
            return false;
        goForward();
        return true;
    }

    appId: "browser"
    onApplicationActiveChanged: {
        if (applicationActive)
            return;
        saveTabs();
        if (webLayer && previews.publicTab)
            webLayer.capture();
    }
    Component.onCompleted: {
        importLegacy();
        restoreTabs();
        if (tabs.count === 0)
            createNewTab(undefined, false);
        closedStore.value = JSON.stringify(recentlyClosed);
        archiveStore.value = JSON.stringify(archivedTabs);
        openExternalRoute(route, routeParams);
    }
    Component.onDestruction: saveTabs()

    ListModel {
        id: tabsModel
    }

    BrowserActions {
        browser: app
    }

    Connections {
        target: Navigation
        function onDeepLinkRequested(appId, route, params) {
            if (appId === "browser")
                app.openExternalRoute(route, params);
        }
    }

    cover: Component {
        BrowserCover {
            title: app.previews.title
            url: app.previews.origin
            thumbnail: app.previews.thumbnail
            onNewTabRequested: {
                app.activate();
                if (app.pageStack.depth > 1)
                    app.pageStack.pop(app.pageStack.find(p => p.objectName === "mainPage"), PageStackAction.Immediate);
                app.createNewTab();
            }
        }
    }

    initialPage: Component {
        MainPage {
            browser: app
        }
    }
}
