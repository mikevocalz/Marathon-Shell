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
}
