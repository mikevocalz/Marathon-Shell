import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0
import MarathonOS.Settings 1.0
import ".."

TestCase {
    id: testCase

    name: "DeveloperSession"
    when: windowShown
    visible: true
    width: 1280
    height: 900

    Component {
        id: appComponent

        SettingsApp {}
    }

    function init() {
        Settings.reset();
        Security.reset();
        Network.reset();
        Power.reset();
        Updates.reset();
        SettingsController.reset();
    }

    function openHub(w, h) {
        const app = createTemporaryObject(appComponent, testCase, {
            width: w,
            height: h
        });
        tryVerify(() => app.pageStack.currentPage !== null);
        verify(app.openPage("developer", PageStackAction.Immediate));
        tryCompare(app.pageStack.currentPage, "status", PageStatus.Active);
        return app;
    }

    function enter(app, name) {
        const hub = app.pageStack.currentPage;
        const row = findChild(hub, name);
        verify(row !== null, name);
        row.clicked(null);
        tryVerify(() => app.pageStack.currentPage !== hub && app.pageStack.currentPage.status === PageStatus.Active);
        return app.pageStack.currentPage;
    }

    function test_logIsBoundedAndLocal() {
        const app = openHub(640, 480);
        const page = enter(app, "developerLogs");
        tryCompare(page, "watching", true);
        Network.wifiSsid = "private network";
        Network.wifiConnected = true;
        compare(page.latest, "Wi-Fi connected");
        for (let i = 0; i < 120; ++i)
            Power.isPluggedIn = !Power.isPluggedIn;
        compare(page.eventCount, 100);
        findChild(page, "recordEvents").clicked(null);
        verify(page.paused);
        const previous = page.latest;
        Network.wifiConnected = false;
        compare(page.latest, previous);
        findChild(page, "clearEvents").clicked(null);
        compare(page.eventCount, 0);
        findChild(page, "recordEvents").clicked(null);
        verify(page.watching);
        const bridge = enter(app, "streamLogs");
        compare(findChild(bridge, "runtimeWorkflow").currentIndex, 1);
        verify(!page.watching);
        compare(Security.calls, []);
    }

    function test_metricsDistinguishIdleFromMissing() {
        const app = openHub(480, 640);
        const page = enter(app, "developerPerformance");
        findChild(page, "pauseSampling").clicked(null);
        verify(!page.measuring);
        page.updateCounters({
            ticks: 100,
            idle: 30
        });
        page.updateCounters({
            ticks: 200,
            idle: 105,
            gpu: 0,
            totalKiB: 2048,
            usedKiB: 512
        });
        compare(page.cpu, 25);
        compare(findChild(page, "gpuLoad").value, "0%");
        compare(findChild(page, "memoryLoad").value, 0.25);
        for (let i = 3; i <= 35; ++i)
            page.updateCounters({
                ticks: 100 * i,
                idle: 105
            });
        compare(page.cpuHistory.length, 30);
        compare(page.cpuHistory[29], 100);
        page.updateCounters({});
        compare(page.cpuHistory.length, 0);
        compare(page.cpu, -1);
        compare(findChild(page, "gpuLoad").value, "Unavailable");
        verify(!findChild(page, "memoryLoad").visible);
    }

    function test_hubResizesInPlace() {
        const app = openHub(320, 480);
        const hub = app.pageStack.currentPage;
        for (const size of [[320, 480], [640, 480], [480, 640], [1280, 800]]) {
            app.width = size[0];
            app.height = size[1];
            tryCompare(hub, "width", size[0]);
            for (const name of ["developerAccess", "developerPerformance", "developerLogs", "developerInput", "developerRuntime"]) {
                const row = findChild(hub, name);
                verify(row !== null, name);
                tryVerify(() => {
                    const x = row.mapToItem(hub, 0, 0).x;
                    return row.width > 0 && x >= -1 && x + row.width <= hub.width + 1;
                }, 3000, name);
            }
        }
        compare(app.pageStack.currentPage, hub);
    }
}
