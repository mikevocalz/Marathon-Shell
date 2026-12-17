import QtQuick
import "../../apps/clock/ClockLogic.js" as ClockLogic

Column {
    id: face
    property bool countdown: false
    property int duration: 300
    property double started: -1
    property double banked: 0
    property double elapsed: 0
    property var laps: []
    readonly property bool ticking: started >= 0
    readonly property bool live: visible && ticking
    signal finished()
    signal back()
    spacing: 20
    function sample(now) {
        if (!ticking) return
        elapsed = banked + Math.max(0, now - started)
        if (countdown && elapsed >= duration * 1000) {
            reset()
            finished()
        }
    }
    function toggle(now) {
        if (!ticking) started = now
        else {
            sample(now)
            banked = elapsed
            started = -1
        }
    }
    function reset() {
        banked = 0
        elapsed = 0
        started = -1
        laps = []
    }
    Timer {
        interval: face.live && !face.countdown ? 80 : 250
        running: face.ticking && (face.visible || face.countdown)
        repeat: true
        onTriggered: face.sample(board.monotonic())
    }
    Text {
        text: face.countdown ? "Timer" : "Stopwatch"
        color: "#52e8c5"; font.pixelSize: 23
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        text: face.countdown ? ClockLogic.formatCountdown(Math.max(0, Math.ceil(face.duration - face.elapsed / 1000)))
                             : ClockLogic.formatStopwatch(face.elapsed)
        color: "white"; font.pixelSize: 49
    }
    Row {
        spacing: 8
        visible: face.countdown && !face.ticking && !face.banked
        Repeater {
            model: [-60, -10, 10, 60]
            Action {
                required property int modelData
                label: (modelData > 0 ? "+" : "−") + (Math.abs(modelData) === 60 ? "1 min" : "10 sec")
                width: 106; height: 56
                onClicked: face.duration = Math.max(10, Math.min(86400, face.duration + modelData))
            }
        }
    }
    Row {
        spacing: 10
        Action {
            width: 219; height: 60; primary: true
            label: face.ticking ? "Pause" : face.banked ? "Resume" : "Start"
            onClicked: face.toggle(board.monotonic())
        }
        Action {
            width: 219; height: 60
            label: !face.countdown && face.ticking ? "Lap" : "Reset"
            onClicked: {
                if (face.countdown || !face.ticking) face.reset()
                else if (face.laps.length < 100) {
                    face.sample(board.monotonic())
                    face.laps = face.laps.concat([face.elapsed])
                }
            }
        }
    }
    Action { width: parent.width; height: 54; label: "Back to Clock"; onClicked: face.back() }
    ListView {
        visible: !face.countdown; width: parent.width; height: 170; clip: true
        model: ClockLogic.lapSplits(face.laps).reverse()
        delegate: Text {
            required property int index
            required property double modelData
            text: "Lap " + (face.laps.length - index) + "      " + ClockLogic.formatStopwatch(modelData)
            height: 40; color: "white"; font.pixelSize: 20
        }
    }
}
