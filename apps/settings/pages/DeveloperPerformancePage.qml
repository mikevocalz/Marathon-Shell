pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import MarathonOS.Settings 1.0

Page {
    id: page

    objectName: "developerPerformancePage"
    property bool paused: false
    readonly property bool measuring: !paused && visible && status === PageStatus.Active && Qt.application.state === Qt.ApplicationActive
    property var sample: ({})
    property var cpuHistory: []
    property real cpu: -1
    property real fps: -1
    property real intervalMs: -1
    // Mutating the counter inside this object does not invalidate QML bindings
    // on every swap. The monitor must not continuously force its own frames.
    property var frames: ({
            start: 0,
            count: 0,
            first: 0,
            last: 0
        })
    readonly property string unavailable: qsTr("Unavailable")

    function memory(kib) {
        return qsTr("%1 MiB").arg(Math.round(kib / 1024).toLocaleString(Qt.locale(), "f", 0));
    }

    function updateCounters(next) {
        const total = next.ticks - sample.ticks;
        const idle = next.idle - sample.idle;
        cpu = total > 0 && idle >= 0 && idle <= total ? 100 * (total - idle) / total : -1;
        cpuHistory = cpu < 0 ? [] : cpuHistory.slice(-29).concat(cpu);
        sample = next;
    }

    function beginSampling() {
        if (measuring)
            SettingsController.samplePerformance();
    }

    function refresh() {
        const now = Date.now();
        const duration = now - frames.start;
        fps = duration > 0 ? frames.count * 1000 / duration : -1;
        intervalMs = frames.count > 1 && frames.last > frames.first ? (frames.last - frames.first) / (frames.count - 1) : -1;
        frames.start = now;
        frames.count = 0;
        SettingsController.samplePerformance();
    }

    onMeasuringChanged: {
        if (measuring) {
            frames.start = Date.now();
            frames.count = 0;
            sample = {};
            cpu = -1;
            cpuHistory = [];
            fps = -1;
            intervalMs = -1;
            Qt.callLater(page.beginSampling);
        }
    }

    Connections {
        target: SettingsController
        enabled: page.measuring

        function onPerformanceSampled(sample) {
            page.updateCounters(sample);
        }
    }

    Connections {
        target: page.measuring ? page.Window.window : null

        function onFrameSwapped() {
            const now = Date.now();
            if (page.frames.count === 0)
                page.frames.first = now;
            page.frames.last = now;
            ++page.frames.count;
        }
    }

    Timer {
        running: page.measuring
        interval: 1000
        repeat: true
        onTriggered: page.refresh()
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column

            width: parent.width

            PageHeader {
                title: qsTr("Performance")
            }
            Label {
                objectName: "frameRate"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Theme.fontSizeHuge
                color: Theme.highlightColor
                text: page.fps < 0 ? "—" : qsTr("%1 fps").arg(Math.round(page.fps))
            }
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: page.paused ? qsTr("Sampling paused") : qsTr("Settings window")
            }
            DetailItem {
                label: qsTr("Mean frame interval")
                value: page.intervalMs > 0 ? qsTr("%1 ms").arg(page.intervalMs.toLocaleString(Qt.locale(), "f", 1)) : "—"
            }
            DetailItem {
                label: qsTr("Display refresh")
                value: SettingsController.displayRefreshRate || page.unavailable
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: qsTr("Scroll this page to measure rendering. A still screen may draw very few frames.")
            }
            SectionHeader {
                text: qsTr("Device load")
            }
            DetailItem {
                objectName: "cpuLoad"
                label: qsTr("CPU")
                value: page.cpu >= 0 ? qsTr("%1%").arg(Math.round(page.cpu)) : page.sample.ticks !== undefined ? qsTr("Measuring…") : page.unavailable
            }
            Row {
                id: history

                visible: page.cpuHistory.length > 0
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                height: Theme.itemSizeSmall
                spacing: Theme.paddingSmall / 2
                Accessible.role: Accessible.Graphic
                Accessible.name: qsTr("CPU usage, last %n sample(s)", "", page.cpuHistory.length)

                Repeater {
                    model: 30

                    Item {
                        required property int index
                        readonly property real load: page.cpuHistory[page.cpuHistory.length - 30 + index] ?? -1

                        width: (history.width - history.spacing * 29) / 30
                        height: history.height
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: Math.max(Theme.paddingSmall / 2, parent.height * parent.load / 100)
                            radius: width / 2
                            color: parent.load < 0 ? Theme.secondaryColor : Theme.highlightColor
                            opacity: parent.load < 0 ? Theme.opacityLow : 1
                        }
                    }
                }
            }
            DetailItem {
                objectName: "gpuLoad"
                label: qsTr("GPU")
                value: page.sample.gpu !== undefined ? qsTr("%1%").arg(page.sample.gpu) : page.unavailable
            }
            ProgressBar {
                objectName: "memoryLoad"
                visible: page.sample.totalKiB > 0
                width: parent.width
                minimumValue: 0
                maximumValue: 1
                value: visible ? page.sample.usedKiB / page.sample.totalKiB : 0
                label: visible ? qsTr("RAM · %1 of %2").arg(page.memory(page.sample.usedKiB)).arg(page.memory(page.sample.totalKiB)) : ""
            }
            DetailItem {
                visible: !(page.sample.totalKiB > 0)
                label: qsTr("RAM")
                value: page.unavailable
            }
            Button {
                objectName: "pauseSampling"
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.paused ? qsTr("Resume") : qsTr("Pause")
                onClicked: page.paused = !page.paused
            }
        }

        VerticalScrollDecorator {}
    }
}
