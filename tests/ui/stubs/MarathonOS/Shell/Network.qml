pragma Singleton
import QtQml

QtObject {
    property int cancelledConnects: 0
    property var availableNetworks: []
    property bool wifiConnected: false
    property string wifiSsid: ""
    property bool wifiAvailable: true
    property bool networkServiceAvailable: true
    signal networkError(string message)
    signal connectionSuccess
    signal connectionFailed(string message)
    function cancelPendingConnection() {
        cancelledConnects++;
    }
    property int scanCount: 0
    function scanWifi() {
        scanCount++;
    }
    function connectToNetwork(ssid, password) {
    }
}
