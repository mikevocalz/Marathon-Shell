import QtQuick
import QtTest
import "../../devices/rabbit/r1" as Rabbit
import "../../shell/qml/components" as Components
import "../../shell/qml/core/LauncherGrid.js" as Grid

TestCase {
    name: "RabbitWheel"
    when: windowShown
    visible: true
    width: 640
    height: 480

    Components.WheelNavigation {
        id: wheel
        anchors.fill: parent
        property int position: 0
        property int launches: 0
        onStepped: direction => position += direction
        onActivated: launches++
    }

    function test_activationGate() {
        const before = wheel.launches;
        wheel.activationEnabled = false;
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Return);
        compare(wheel.position, 1);
        compare(wheel.launches, before);
        keyClick(Qt.Key_Up);
        wheel.activationEnabled = true;
    }

    function test_sources() {
        wheel.inputMode = "angle";
        mouseWheel(wheel, 20, 20, 0, -120);
        compare(wheel.position, 1);
        mouseWheel(wheel, 20, 20, 0, 120);
        keyClick(Qt.Key_Down);
        wheel.turn(-60);
        compare(wheel.position, 0);
        wheel.turn(-60);
        compare(wheel.position, 1);
        wheel.turn(-90);
        wheel.turn(120);
        compare(wheel.position, 0);
        wheel.turn(-60);
        wheel.enabled = false;
        wheel.enabled = true;
        wheel.turn(-60);
        compare(wheel.position, 0);
        wheel.inputMode = "screen";
        wheel.turn(-20);
        compare(wheel.position, 2);
        wheel.turn(20);
        wheel.inputMode = "off";
        wheel.turn(-120);
        keyClick(Qt.Key_Down);
        compare(wheel.position, 0);
        wheel.inputMode = "keys";
    }

    function test_keys() {
        keyClick(Qt.Key_Down);
        compare(wheel.position, 1);
        keyClick(Qt.Key_Up);
        compare(wheel.position, 0);
        keyClick(Qt.Key_Return);
        compare(wheel.launches, 1);
        wheel.enabled = false;
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Return);
        compare(wheel.position, 0);
        compare(wheel.launches, 1);
        wheel.enabled = true;
    }

    Component {
        id: preview
        Rabbit.Preview {}
    }

    function test_rotation() {
        const panel = createTemporaryObject(preview, null);
        verify(panel !== null);
        verify(panel.portrait);
        tryCompare(panel, "capacity", 12);
        for (let i = 0; i < 11; ++i)
            panel.step(1);
        compare(panel.selectedApp, 10);
        compare(panel.page, 0);
        compare(panel.selected, 10);
        panel.portrait = false;
        tryCompare(panel, "capacity", 10);
        compare(panel.page, 1);
        compare(panel.selected, 0);
        panel.portrait = true;
        tryCompare(panel, "capacity", 12);
        compare(panel.page, 0);
        compare(panel.selected, 10);
        compare(panel.selectedApp, 10);
        panel.close();
    }

    function test_geometry() {
        compare(Grid.columns(320, 1, 6, true), 2);
        compare(Grid.columns(480, 0.8, 6, true), 4);
        compare(Grid.columns(480, 0.8, 6, false), 6);
        compare(Grid.rows(320, 110, true), 1);
        compare(Grid.rows(480, 69, true), 2);
        compare(Grid.rows(480, 69), 3);
        compare(Grid.rows(640, 69, true), 3);
        compare(Grid.columns(480, 0.8, 0, true), 4);
        compare(Grid.columns(480, 1.2, 0, true), 3);
        compare(Grid.columns(480, 0.8, 0), 5);
        compare(Grid.columns(640, 0.8, 0), 5);
        compare(Grid.rows(480, 110, true), 1);
    }

    function test_boundaries() {
        compare(Grid.wheelIndex(0, -1, 10, 0, 1), -1);
        compare(Grid.wheelIndex(0, -1, 10, 13, 1), 0);
        compare(Grid.wheelIndex(1, -1, 10, 13, -1), 12);
        compare(Grid.wheelIndex(0, 0, 10, 13, -1), -1);
        compare(Grid.wheelIndex(1, 2, 10, 13, 1), -1);
        compare(Grid.wheelIndex(2, 0, 10, 13, -1), -1);
        compare(Grid.wheelIndex(0, 0, 0, 13, 1), -1);
    }

    function test_everyAppReachable() {
        for (const capacity of [4, 10, 12]) {
            for (let count = 1; count <= 52; ++count) {
                for (let i = 0; i < count; ++i) {
                    const page = Math.floor(i / capacity);
                    const cell = i % capacity;
                    compare(Grid.wheelIndex(page, cell, capacity, count, 1), i + 1 < count ? i + 1 : -1);
                    compare(Grid.wheelIndex(page, cell, capacity, count, -1), i - 1);
                }
            }
        }
    }
}
