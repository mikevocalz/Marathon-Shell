import QtQuick
import QtTest
import QtWebEngine
import "../components"

TestCase {
    id: testCase

    name: "BrowserWebProfiles"
    when: windowShown
    visible: true
    width: 320
    height: 240

    ListModel {
        id: rows
    }

    QtObject {
        id: browserStub

        property int currentTabIndex: -1
        property var tabs: rows
    }

    Component {
        id: webLayerComponent

        WebLayer {
            width: testCase.width
            height: testCase.height
            browser: browserStub
        }
    }

    Component {
        id: storageViewComponent

        WebEngineView {
            width: testCase.width
            height: testCase.height
        }
    }

    function test_privateProfileIsReplacedBetweenSessions() {
        const layer = createTemporaryObject(webLayerComponent, testCase);
        verify(layer !== null);
        verify(layer.privateProfile !== null);
        verify(layer.privateProfile.offTheRecord);
        compare(layer.privateProfile.httpCacheType, WebEngineProfile.MemoryHttpCache);
        compare(layer.privateProfile.persistentCookiesPolicy, WebEngineProfile.NoPersistentCookies);

        const first = layer.privateProfile;
        verify(layer.clearPrivateData());
        verify(layer.privateProfile !== null);
        verify(layer.privateProfile !== first);
        verify(layer.privateProfile.offTheRecord);

        const second = layer.privateProfile;
        verify(layer.clearPrivateData());
        verify(layer.privateProfile !== second);
    }

    function test_privateProfileDropsLivePageLocalStorage() {
        const layer = createTemporaryObject(webLayerComponent, testCase);
        verify(layer !== null);
        verify(layer.privateProfile !== null);

        const writer = createTemporaryObject(storageViewComponent, testCase, {
            profile: layer.privateProfile,
            url: Qt.resolvedUrl("private-storage.html?write=1")
        });
        verify(writer !== null);
        tryCompare(writer, "title", "shuri-private-value", 15000);
        writer.destroy();
        wait(0);

        verify(layer.clearPrivateData());
        const reader = createTemporaryObject(storageViewComponent, testCase, {
            profile: layer.privateProfile,
            url: Qt.resolvedUrl("private-storage.html")
        });
        verify(reader !== null);
        tryCompare(reader, "title", "empty", 15000);
    }
}
