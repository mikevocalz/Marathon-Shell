import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0
import ".."

TestCase {
    id: testCase

    name: "DeveloperInput"
    when: windowShown
    visible: true
    width: 720
    height: 960

    Component {
        id: appComponent

        SettingsApp {}
    }

    function init() {
        Settings.reset();
        Navigation.reset();
        Security.reset();
    }

    function openPanel(w, h) {
        const app = createTemporaryObject(appComponent, testCase, {
            width: w,
            height: h
        });
        verify(app !== null);
        tryVerify(() => app.pageStack.currentPage !== null);
        verify(app.openPage("developer", PageStackAction.Immediate));
        const hub = app.pageStack.currentPage;
        tryCompare(hub, "status", PageStatus.Active);
        findChild(hub, "developerInput").clicked(null);
        tryVerify(() => app.pageStack.currentPage !== hub && !app.pageStack.busy);
        const page = app.pageStack.currentPage;
        tryCompare(page, "status", PageStatus.Active);
        compare(page.objectName, "developerInputPage");
        return page;
    }

    function test_wheelAndKeys() {
        const page = openPanel(640, 480);
        const pad = findChild(page, "inputTestPad");
        pad.forceActiveFocus();
        tryCompare(pad, "activeFocus", true);
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Up);
        compare(page.forwardSteps, 2);
        compare(page.reverseSteps, 1);
        compare(page.lastKey, "Up");
        keyClick(Qt.Key_Return);
        compare(page.lastKey, "Enter");
        // Ordinary text is never recorded.
        keyClick(Qt.Key_A);
        compare(page.lastKey, "Enter");
        findChild(page, "resetInput").clicked(null);
        compare(page.forwardSteps, 0);
        compare(page.reverseSteps, 0);
        compare(page.lastKey, "");
        verify(pad.activeFocus);
    }

    function test_twoContacts() {
        const page = openPanel(480, 640);
        const pad = findChild(page, "inputTouchArea");
        const x = Math.round(pad.width / 3);
        const y = Math.round(pad.height / 2);
        verify(x > 0 && y > 0);
        touchEvent(pad).press(0, pad, x, y).press(1, pad, 2 * x, y).commit();
        tryCompare(page, "contacts", 2);
        compare(page.peakContacts, 2);
        touchEvent(pad).release(0, pad, x, y).release(1, pad, 2 * x, y).commit();
        tryCompare(page, "contacts", 0);
        compare(page.peakContacts, 2);
        findChild(page, "resetInput").clicked(null);
        compare(page.peakContacts, 0);
    }

    function test_cameraRequiresExplicitAction() {
        const page = openPanel(320, 480);
        compare(Navigation.launched, []);
        for (const name of ["inputTestPad", "resetInput", "openCamera"]) {
            const control = findChild(page, name);
            tryVerify(() => control.width > 0 && control.x >= 0 && control.x + control.width <= page.width);
        }
        findChild(page, "openCamera").clicked(null);
        compare(Navigation.launched, ["camera"]);
    }
}
