import QtQuick
import QtWebEngine

Item {
    id: profiles
    readonly property alias normalProfile: normal
    readonly property alias privateProfile: privateData

    function clearSiteData() {
        normal.cookieStore.deleteAllCookies();
        normal.clearHttpCache();
        clearPrivateData();
    }

    function clearPrivateData() {
        privateData.cookieStore.deleteAllCookies();
        privateData.clearHttpCache();
    }

    WebEngineProfile {
        id: normal
        Component.onCompleted: {
            storageName = "shuri-r1";
            offTheRecord = false;
            httpCacheType = WebEngineProfile.DiskHttpCache;
            persistentCookiesPolicy = WebEngineProfile.AllowPersistentCookies;
        }
    }
    WebEngineProfile {
        id: privateData
        Component.onCompleted: {
            offTheRecord = true;
            httpCacheType = WebEngineProfile.MemoryHttpCache;
            persistentCookiesPolicy = WebEngineProfile.NoPersistentCookies;
        }
    }
}
