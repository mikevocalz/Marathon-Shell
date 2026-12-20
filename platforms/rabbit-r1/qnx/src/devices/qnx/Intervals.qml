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
    signal finished
    signal back
    spacing: R1Theme.spacing.md
    readonly property real halfWidth: (width - R1Theme.spacing.sm) / 2
    function sample(now) {
        if (!ticking)
            return;
        elapsed = banked + Math.max(0, now - started);
        if (countdown && elapsed >= duration * 1000) {
            reset();
            finished();
        }
    }
    function toggle(now) {
        if (!ticking)
            started = now;
        else {
            sample(now);
            banked = elapsed;
            started = -1;
        }
    }
    function reset() {
        banked = 0;
        elapsed = 0;
        started = -1;
        laps = [];
    }
    Timer {
        interval: face.live && !face.countdown ? 80 : 250
        running: face.ticking && (face.visible || face.countdown)
        repeat: true
        onTriggered: face.sample(board.monotonic())
    }
    Text {
        text: face.countdown ? qsTr("Timer") : qsTr("Stopwatch")
        color: R1Theme.colors.accent
        font.pixelSize: R1Theme.typography.sizeTitle3
        Accessible.role: Accessible.Heading
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        text: face.countdown ? ClockLogic.formatCountdown(Math.max(0, Math.ceil(face.duration - face.elapsed / 1000))) : ClockLogic.formatStopwatch(face.elapsed)
        color: R1Theme.colors.textPrimary
        font.pixelSize: R1Theme.typography.sizeTitle1 * 1.25
    }
    Row {
        id: steps
        spacing: R1Theme.spacing.xs
        visible: face.countdown && !face.ticking && !face.banked
        Repeater {
            model: [-60, -10, 10, 60]
            Action {
                required property int modelData
                label: (modelData > 0 ? "+" : "−") + (Math.abs(modelData) === 60 ? qsTr("1 min") : qsTr("10 sec"))
                Accessible.name: (modelData > 0 ? qsTr("Add %1") : qsTr("Remove %1")).arg(Math.abs(modelData) === 60 ? qsTr("1 minute") : qsTr("10 seconds"))
                width: (face.width - 3 * steps.spacing) / 4
                onClicked: face.duration = Math.max(10, Math.min(86400, face.duration + modelData))
            }
        }
    }
    Row {
        spacing: R1Theme.spacing.sm
        Action {
            width: face.halfWidth
            height: R1Theme.constants.touchTargetSmall
            primary: true
            label: face.ticking ? qsTr("Pause") : face.banked ? qsTr("Resume") : qsTr("Start")
            onClicked: face.toggle(board.monotonic())
        }
        Action {
            width: face.halfWidth
            height: R1Theme.constants.touchTargetSmall
            label: !face.countdown && face.ticking ? qsTr("Lap") : qsTr("Reset")
            onClicked: {
                if (face.countdown || !face.ticking)
                    face.reset();
                else if (face.laps.length < 100) {
                    face.sample(board.monotonic());
                    face.laps = face.laps.concat([face.elapsed]);
                }
            }
        }
    }
    Action {
        width: parent.width
        label: qsTr("Back to Clock")
        onClicked: face.back()
    }
    ListView {
        visible: !face.countdown
        width: parent.width
        height: R1Theme.u(170)
        clip: true
        model: ClockLogic.lapSplits(face.laps).reverse()
        delegate: Text {
            required property int index
            required property double modelData
            text: qsTr("Lap %1").arg(face.laps.length - index) + "      " + ClockLogic.formatStopwatch(modelData)
            height: R1Theme.spacing.xxl
            verticalAlignment: Text.AlignVCenter
            color: R1Theme.colors.textPrimary
            font.pixelSize: R1Theme.typography.sizeBody
        }
    }
}
