import QtQuick
import QtWebEngine

Item {
    id: profiles
    readonly property alias normalProfile: normal
    property var privateProfile: null

    function clearSiteData() {
        normal.cookieStore.deleteAllCookies();
        normal.clearHttpCache();
        clearPrivateData();
    }

    function clearPrivateData() {
        // An off-the-record profile retains DOM storage for its lifetime.
        // Replace the object between private sessions so localStorage and
        // IndexedDB disappear with the previous renderer and profile.
        const previous = privateProfile;
        privateProfile = privateProfileComponent.createObject(profiles);
        if (previous)
            previous.destroy();
    }

    Component.onCompleted: clearPrivateData()

    WebEngineProfile {
        id: normal
        Component.onCompleted: {
            storageName = "shuri-r1";
            offTheRecord = false;
            httpCacheType = WebEngineProfile.DiskHttpCache;
            persistentCookiesPolicy = WebEngineProfile.AllowPersistentCookies;
        }
    }

    Component {
        id: privateProfileComponent
        WebEngineProfile {
            offTheRecord: true
            httpCacheType: WebEngineProfile.MemoryHttpCache
            persistentCookiesPolicy: WebEngineProfile.NoPersistentCookies
        }
    }
}
