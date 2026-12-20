import QtQuick
import QtQuick.Window
import QtTest
import MarathonOS.Shell
import "../../shell/qml/components/oobe"

TestCase {
    name: "OobeOnline"
    when: windowShown

    Window {
        width: 540
        height: 1140
        visible: true

        OobeOnline {
            id: beat

            anchors.fill: parent
        }
    }

    SignalSpy {
        id: doneSpy

        target: beat
        signalName: "done"
    }

    function init() {
        doneSpy.clear();
    }

    function cleanup() {
        SystemStatusStore.isWifiOn = false;
        Network.availableNetworks = [];
        Network.wifiConnected = false;
        Network.wifiSsid = "";
        Network.wifiAvailable = true;
        Network.networkServiceAvailable = true;
        beat.scanFailed = false;
    }

    function network(ssid, strength) {
        return {
            ssid: ssid,
            strength: strength,
            secured: true,
            security: "WPA2/WPA3",
            connected: false
        };
    }

    function test_connectedNetworkComesFirstAndLit() {
        SystemStatusStore.isWifiOn = true;
        Network.availableNetworks = [network("Cafe", 90), network("Home", 60)];
        Network.wifiConnected = true;
        Network.wifiSsid = "Home";
        let home = null;
        tryVerify(() => (home = findChild(beat, "oobeNetwork-Home")) && home.visible);
        const cafe = findChild(beat, "oobeNetwork-Cafe");
        verify(home.connected);
        verify(!home.enabled);
        verify(!cafe.connected);
        verify(home.lit);
        verify(!cafe.lit);
        tryVerify(() => home.y < cafe.y);
        verify(findChild(home, "oobeNetworkStatus").visible);
        verify(!findChild(cafe, "oobeNetworkStatus").visible);
    }

    function test_continueAdvances() {
        SystemStatusStore.isWifiOn = true;
        mouseClick(findChild(beat, "oobeContinue"));
        compare(doneSpy.count, 1);
    }

    function test_notNowAdvancesWithoutConnecting() {
        SystemStatusStore.isWifiOn = true;
        Network.availableNetworks = [network("Cafe", 90)];
        mouseClick(findChild(beat, "oobeNotNow"));
        compare(doneSpy.count, 1);
        verify(!Network.wifiConnected);
    }

    function test_wifiOffShowsTheSwitchAndNotNowWorks() {
        SystemStatusStore.isWifiOn = false;
        verify(findChild(beat, "oobeWifiSwitch").visible);
        verify(!findChild(beat, "oobeJoinOther").visible);
        mouseClick(findChild(beat, "oobeNotNow"));
        compare(doneSpy.count, 1);
    }

    Component {
        id: beatComponent

        OobeOnline {
            anchors.fill: parent
        }
    }

    function test_scansOnceWhenCreatedVisibleWithWifiOn() {
        SystemStatusStore.isWifiOn = true;
        const before = Network.scanCount;
        const b = createTemporaryObject(beatComponent, beat.parent);
        compare(Network.scanCount, before + 1);
        b.visible = false;
        compare(Network.scanCount, before + 1);
        b.visible = true;
        compare(Network.scanCount, before + 2);
    }

    function test_failedScanIsNotAnEmptyList() {
        SystemStatusStore.isWifiOn = true;
        const b = createTemporaryObject(beatComponent, beat.parent);
        const title = findChild(b, "oobeScanTitle");
        Network.networkError("Failed to scan for networks");
        tryCompare(title, "visible", true);
        compare(title.text, "Couldn't scan for Wi-Fi");
        compare(findChild(b, "oobeScanHint").text, "You can skip this and connect later in Settings.");
        verify(findChild(b, "oobeScanAgain").visible);

        b.rescan();
        compare(title.text, "No networks found");
    }

    function test_noWifiDeviceSaysScanningCannotWork() {
        SystemStatusStore.isWifiOn = true;
        Network.wifiAvailable = false;
        const b = createTemporaryObject(beatComponent, beat.parent);
        b.firstScanDone = true;
        const title = findChild(b, "oobeScanTitle");
        tryCompare(title, "visible", true);
        compare(title.text, "Couldn't scan for Wi-Fi");
        verify(!findChild(b, "oobeScanAgain").visible);
    }

    function test_missingNetworkServiceSaysScanningCannotWork() {
        SystemStatusStore.isWifiOn = true;
        Network.networkServiceAvailable = false;
        const b = createTemporaryObject(beatComponent, beat.parent);
        b.firstScanDone = true;
        const title = findChild(b, "oobeScanTitle");
        tryCompare(title, "visible", true);
        compare(title.text, "Couldn't scan for Wi-Fi");
        verify(b.scanBroken);
    }

    function test_emptyScanSaysNoNetworksFound() {
        SystemStatusStore.isWifiOn = true;
        const b = createTemporaryObject(beatComponent, beat.parent);
        b.firstScanDone = true;
        const title = findChild(b, "oobeScanTitle");
        tryCompare(title, "visible", true);
        compare(title.text, "No networks found");
        compare(findChild(b, "oobeScanHint").text, "Move closer to a router, then scan again.");
    }

    function test_noBackStateToConsume() {
        verify(!beat.handleBack());
    }
}
