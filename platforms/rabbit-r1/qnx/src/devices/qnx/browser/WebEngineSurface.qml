import QtQuick
import QtWebEngine

WebEngineView {
    id: web
    signal loaded(string address, string title)
    signal failed(string message)
    signal follow(string address)
    signal navigationStarted(string address)
    required property bool privateMode
    property string pendingAddress: ""
    // Qt's default URL display format decodes spaces. Leave existing escapes
    // intact so an already-encoded search or redirect is never encoded twice.
    function encoded(value) {
        return value.toString().replace(/ /g, "%20");
    }
    function navigate(address) {
        if (encoded(url) === address)
            reload();
        else
            url = address;
    }
    function step(amount) {
        runJavaScript("window.scrollBy(0," + (Number(amount) * 68) + ")");
    }
    // Public and private tabs must never share a cookie jar. The Loader gives
    // this view the active tab's mode before navigate() is called, and tab
    // switches destroy the view before another profile is selected.
    profile: privateMode ? privateProfile : normalProfile
    WebEngineProfile {
        id: normalProfile
        Component.onCompleted: {
            storageName = "shuri-r1";
            offTheRecord = false;
            httpCacheType = WebEngineProfile.DiskHttpCache;
            persistentCookiesPolicy = WebEngineProfile.AllowPersistentCookies;
        }
    }
    WebEngineProfile {
        id: privateProfile
        Component.onCompleted: {
            offTheRecord = true;
            httpCacheType = WebEngineProfile.MemoryHttpCache;
            persistentCookiesPolicy = WebEngineProfile.NoPersistentCookies;
        }
    }
    settings.localContentCanAccessFileUrls: false
    settings.localContentCanAccessRemoteUrls: false
    settings.javascriptCanOpenWindows: false
    settings.fullScreenSupportEnabled: false
    onNavigationRequested: request => {
        if (!request.isMainFrame)
            return;
        const next = encoded(request.url);
        const from = pendingAddress || encoded(url);
        const downgrade = request.navigationType === WebEngineNavigationRequest.RedirectNavigation && /^https:/i.test(from) && /^http:/i.test(next);
        if (!board.webAddress(next) || downgrade) {
            request.reject();
            pendingAddress = "";
            web.failed(downgrade ? "Unsafe redirect blocked." : "Only HTTP and HTTPS pages can open here.");
            return;
        }
        // In-page links and scripted navigations bypass Browser.visit().
        // Notify the owner without dispatching a second request.
        pendingAddress = next;
        web.navigationStarted(next);
    }
    onLoadingChanged: info => {
        if (info.status === WebEngineView.LoadStartedStatus && !pendingAddress) {
            const next = encoded(info.url);
            if (board.webAddress(next)) {
                pendingAddress = next;
                web.navigationStarted(next);
            }
        } else if (info.status === WebEngineView.LoadSucceededStatus) {
            pendingAddress = "";
            const committed = encoded(url);
            if (board.webAddress(committed))
                web.loaded(committed, title);
            else
                web.failed("This page has an unavailable address.");
        } else if (info.status === WebEngineView.LoadFailedStatus && info.errorCode !== -3) {
            pendingAddress = "";
            web.failed("Page unavailable. Check your connection and address.");
        }
    }
}
