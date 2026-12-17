import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0
import MarathonOS.Settings 1.0
import ".."

TestCase {
    id: testCase

    name: "DeveloperRuntime"
    when: windowShown
    visible: true
    width: 640
    height: 480

    Component {
        id: appComponent

        SettingsApp {
            width: 640
            height: 480
        }
    }

    function init() {
        Settings.reset();
        Security.reset();
        Updates.reset();
        SettingsController.reset();
        SettingsController.remoteAddressList = [
            {
                kind: "usb",
                address: "172.16.42.1"
            },
            {
                kind: "wifi",
                address: "192.168.1.20"
            }
        ];
    }

    function openRuntime() {
        const app = createTemporaryObject(appComponent, testCase);
        tryVerify(() => app.pageStack.currentPage !== null);
        verify(app.openPage("developer", PageStackAction.Immediate));
        const hub = app.pageStack.currentPage;
        tryCompare(hub, "status", PageStatus.Active);
        findChild(hub, "developerRuntime").clicked(null);
        tryVerify(() => app.pageStack.currentPage !== hub && app.pageStack.currentPage.status === PageStatus.Active);
        const page = app.pageStack.currentPage;
        compare(page.objectName, "developerRuntimePage");
        return {
            app: app,
            page: page
        };
    }

    function test_remoteStateAndTask() {
        const s = openRuntime();
        const command = findChild(s.page, "runtimeCommand");
        verify(!findChild(s.page, "runtimeAccess").enabled);
        compare(command.text, "");
        Security.remoteConnection = "on";
        tryCompare(command, "text", "python3 tools/mdb/mdb.py user@172.16.42.1 metro");
        findChild(s.page, "runtimeAddress").currentIndex = 1;
        findChild(s.page, "runtimeWorkflow").currentIndex = 2;
        compare(command.text, "python3 tools/mdb/mdb.py user@192.168.1.20 install example.marathon");
        SettingsController.remoteAddressList = [];
        s.page.refresh();
        compare(command.text, "");
        verify(!findChild(s.page, "runtimeCopy").visible);
        compare(Security.calls, []);
    }

    function test_separateMomenticsTarget() {
        Security.remoteConnection = "on";
        const s = openRuntime();
        findChild(s.page, "runtimeWorkflow").currentIndex = 4;
        const target = findChild(s.page, "runtimeQnxTarget");
        const command = findChild(s.page, "runtimeCommand");
        compare(command.text, "");
        target.text = "root@qnx.local";
        compare(command.text, "");
        target.text = "user@host;echo";
        compare(command.text, "");
        target.text = "user@board.local";
        compare(command.text, "python3 tools/mdb/mdb.py user@board.local momentics");
        findChild(s.page, "runtimeWorkflow").currentIndex = 3;
        compare(command.text, "python3 tools/mdb/mdb.py user@172.16.42.1 recovery");
        compare(Updates.calls, []);
    }

    function test_recoveryDetails() {
        Updates.state = "rolledBack";
        Updates.rolledBackVersion = "26101801";
        const s = openRuntime();
        const update = findChild(s.page, "runtimeUpdates");
        verify(update.description.includes(Updates.rolledBackVersion));
        verify(update.description.includes(Updates.osVersion));
        update.clicked(null);
        tryVerify(() => s.app.pageStack.currentPage !== s.page && s.app.pageStack.currentPage.status === PageStatus.Active);
        verify(findChild(s.app.pageStack.currentPage, "hintLabel").text.includes(Updates.osVersion));
        compare(Updates.calls, []);
    }
}
