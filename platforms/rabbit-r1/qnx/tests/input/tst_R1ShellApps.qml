import QtQuick
import QtTest
import "../../src/devices/qnx" as R1

TestCase {
    id: host
    name: "R1ShellApps"
    when: windowShown
    visible: true
    width: 480
    height: 640
    property string page: ""
    property bool locked: false
    property bool quickOpen: false
    property bool alertShown: false
    property int powerState: 0
    property string callNumber: ""
    property int lineState: 0
    readonly property bool callPresent: lineState >= 4 && lineState <= 8
    property string voiceLabel: "Voice unavailable"
    property int missed: 0
    property var dataStore: ({})
    property date now: new Date(2026, 11, 25)
    property date day: now
    property bool clockSet: true
    property int nextAlarm: 0
    property int batteryMv: 3700
    property int volume: 55
    property int delayIndex: 0
    property bool reverse: false
    property bool twelveHour: true
    property string wifiLabel: "Wi-Fi off"
    property string timeText: "09:51"
    property bool persistentStorage: false
    property bool networks: false
    property bool statusOpen: false
    property bool controls: false
    property bool showPower: false
    function open(n) {
        page = n;
    }
    function showQuick() {
        quickOpen = true;
    }
    function commit(patch) {
        dataStore = Object.assign({}, dataStore, patch);
        return true;
    }
    function startPhone(n) {
        callNumber = n;
        lineState = 4;
        return true;
    }
    function answerPhone() {
        lineState = 7;
    }
    function endPhone() {
        lineState = 3;
    }
    R1.Phone {
        id: phone
        shell: host
        iconFont: Qt.application.font.family
        width: 444
        height: 510
        visible: host.page === "Phone"
    }
    R1.Hub {
        id: hub
        shell: host
        iconFont: Qt.application.font.family
        width: 444
        height: 510
        visible: host.page === "Hub"
    }
    R1.SettingsList {
        id: settings
        shell: host
        panel: host
        iconFont: Qt.application.font.family
        width: 444
        height: 510
        visible: host.page === "Settings"
    }
    function init() {
        page = "Phone";
        locked = false;
        networks = false;
        lineState = 0;
        callNumber = "";
        missed = 0;
        phone.digits = "";
        phone.tab = 0;
        phone.cursor = -1;
        hub.filter = 0;
        dataStore = {
            events: [
                {
                    date: "2026-12-25",
                    title: "Review",
                    time: "00:00",
                    allDay: true
                }
            ],
            notes: []
        };
    }
    function test_no_service() {
        phone.step(1);
        phone.step(0);
        compare(phone.digits, "1");
        phone.digits = "+12025550123";
        phone.choose(13);
        compare(callNumber, "");
        lineState = 3;
        for (const n of ["911", "112", "12345#", "*12345", "1;2", "+"]) {
            phone.digits = n;
            phone.choose(13);
            compare(callNumber, "");
        }
    }
    function test_phone() {
        lineState = 3;
        phone.digits = "+12025550123";
        phone.choose(14);
        compare(phone.saved.length, 1);
        phone.choose(13);
        compare(callNumber, "+12025550123");
        compare(phone.recent.length, 1);
        phone.choose(1);
        compare(lineState, 3);
        phone.tab = 1;
        phone.digits = "";
        phone.choose(0);
        compare(phone.digits, callNumber);
        compare(lineState, 3);
        lineState = 6;
        phone.enabled = false;
        phone.choose(0);
        compare(lineState, 6);
        phone.enabled = true;
        phone.choose(0);
        compare(lineState, 7);
    }
    function test_hub() {
        page = "Hub";
        missed = 2;
        hub.filter = 1;
        hub.step(1);
        hub.step(0);
        compare(page, "Phone");
        compare(missed, 0);
        page = "Hub";
        hub.filter = 3;
        hub.step(1);
        now = new Date(2026, 11, 25, 10, 1);
        hub.step(0);
        compare(page, "Calendar");
    }
    function test_settings() {
        page = "Settings";
        settings.currentIndex = -1;
        settings.step(1);
        settings.step(0);
        verify(networks);
        networks = false;
        settings.step(1);
        locked = true;
        settings.step(0);
        compare(page, "Settings");
        locked = false;
        settings.step(0);
        compare(page, "Phone");
    }
}
