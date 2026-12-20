pragma ComponentBehavior: Bound

import QtQuick
import QtWebEngine
import MarathonApp.Browser

// The tabs' web views, one per row of browser.tabs; only the current one shows.
Item {
    id: root

    readonly property var searchBridge: BrowserData.searchAvailable ? BrowserData : null
    property var browser
    property real recoveryHeight: 0

    function recover(tabId) {
        const tab = repeater.itemAt(browser.currentTabIndex) as BrowserTab;
        if (tab && tab.tabId === tabId && !browser.editingAddress)
            tab.recover();
    }
    property alias normalProfile: normalProfile
    property var privateProfile: null

    signal scrolled(real y)

    function currentView() {
        const tab = repeater.itemAt(browser.currentTabIndex) as BrowserTab;
        return tab ? tab.view : null;
    }

    function goBack() {
        const view = currentView();
        if (view && view.canGoBack)
            view.goBack();
    }

    function goForward() {
        const view = currentView();
        if (view && view.canGoForward)
            view.goForward();
    }

    function reloadOrStop() {
        const view = currentView();
        if (!view)
            return;
        if (view.loading) {
            view.triggerWebAction(WebEngineView.Stop);
        } else {
            view.triggerWebAction(WebEngineView.ReloadAndBypassCache);
        }
    }

    function discard(index) {
        const tab = repeater.itemAt(index) as BrowserTab;
        if (!tab)
            return;
        tab.view.lifecycleState = WebEngineView.LifecycleState.Discarded;
        tab.view.stop();
    }

    function capture() {
        const tab = repeater.itemAt(browser.currentTabIndex) as BrowserTab;
        if (tab)
            tab.capture();
    }

    function clearSiteData() {
        const normalCleared = BrowserData.clearCookiesAndCache(normalProfile);
        const privateCleared = clearPrivateData();
        return normalCleared && privateCleared;
    }

    function clearPrivateData() {
        // Off-the-record WebEngine profiles retain DOM storage for their
        // lifetime. Replacing the profile between private sessions removes
        // localStorage and IndexedDB together with cookies and cache.
        const replacement = privateProfileComponent.createObject(root);
        if (!replacement)
            return false;
        const previous = privateProfile;
        privateProfile = replacement;
        if (previous)
            previous.destroy();
        return true;
    }

    WebEngineProfile {
        id: normalProfile

        httpUserAgent: "Mozilla/5.0 (Linux; Android 13) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Mobile Safari/537.36"
        Component.onCompleted: {
            storageName = "normal";
            offTheRecord = false;
            httpCacheType = WebEngineProfile.DiskHttpCache;
            persistentCookiesPolicy = WebEngineProfile.AllowPersistentCookies;
        }
    }

    Component {
        id: privateProfileComponent

        WebEngineProfile {
            httpUserAgent: normalProfile.httpUserAgent
            offTheRecord: true
            httpCacheType: WebEngineProfile.MemoryHttpCache
            persistentCookiesPolicy: WebEngineProfile.NoPersistentCookies
        }
    }

    Component.onCompleted: {
        if (!clearPrivateData())
            console.warn("Browser: failed to create the private WebEngine profile");
    }

    Repeater {
        id: repeater

        model: root.browser.tabs

        BrowserTab {
            width: root.width
            height: root.height
            browser: root.browser
            // To qmllint, this file's root and its WebLayer type are two types.
            webLayer: root // qmllint disable incompatible-type
        }
    }
}
