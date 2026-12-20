import QtQuick
import "../../apps/clock/ClockLogic.js" as Clock
import "Alarms.js" as Schedule

Item {
    id: view
    required property var shell
    property int editIndex: -2
    property int hour: 7
    property int minute: 0
    property var days: []
    readonly property var weekdays: [qsTr("Su"), qsTr("Mo"), qsTr("Tu"), qsTr("We"), qsTr("Th"), qsTr("Fr"), qsTr("Sa")]
    readonly property var weekdayNames: [qsTr("Sunday"), qsTr("Monday"), qsTr("Tuesday"), qsTr("Wednesday"), qsTr("Thursday"), qsTr("Friday"), qsTr("Saturday")]
    readonly property real halfWidth: (width - R1Theme.spacing.sm) / 2
    function edit(i) {
        const a = shell.alarms[i];
        const t = Clock.parseTime(a ? a.time : "07:00");
        hour = t.hour;
        minute = t.minute;
        days = a ? a.repeat.slice() : [];
        editIndex = i;
    }
    function step(delta) {
        if (editIndex !== -2)
            minute = (minute + delta + 60) % 60;
        else if (list.count)
            list.currentIndex = Math.max(0, Math.min(list.count - 1, list.currentIndex + delta));
    }
    function select() {
        if (editIndex !== -2)
            save();
        else
            edit(list.count ? list.currentIndex : -1);
    }
    function save() {
        if (!shell.clockSet)
            return;
        const rows = shell.alarms.slice();
        const a = Schedule.schedule(Clock.timeString(hour, minute), days, true, shell.now);
        if (editIndex < 0)
            rows.push(a);
        else
            rows[editIndex] = a;
        if (shell.storeAlarms(rows))
            editIndex = -2;
    }
    Column {
        id: overview
        width: parent.width
        spacing: R1Theme.spacing.sm
        visible: view.editIndex === -2
        Row {
            spacing: R1Theme.spacing.sm
            Action {
                label: qsTr("Back to Clock")
                width: view.halfWidth
                onClicked: view.shell.clockView = 0
            }
            Action {
                label: qsTr("New alarm")
                width: view.halfWidth
                primary: true
                enabled: view.shell.clockSet && list.count < 16
                opacity: enabled ? 1 : 0.45
                onClicked: view.edit(-1)
            }
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            color: R1Theme.colors.textSecondary
            font.pixelSize: R1Theme.typography.sizeBody
            text: !view.shell.clockSet ? qsTr("Set the clock to schedule an alarm.") : !view.shell.alarms.length ? qsTr("No alarms set") : view.shell.nextAlarm ? Clock.alarmIn(new Date(view.shell.nextAlarm), view.shell.now) : qsTr("All alarms off")
        }
        Action {
            visible: !!view.shell.snooze
            label: qsTr("Cancel snooze")
            width: parent.width
            onClicked: view.shell.commit({
                snooze: 0
            })
        }
        ListView {
            id: list
            width: parent.width
            height: Math.max(0, view.height - y)
            clip: true
            spacing: R1Theme.spacing.sm
            model: view.shell.alarms
            delegate: Rectangle {
                id: alarmRow
                required property var modelData
                required property int index
                readonly property string timeText: view.shell.formatTime(new Date(2026, 0, 1, hm.hour, hm.minute))
                readonly property var hm: Clock.parseTime(modelData.time)
                readonly property string repeatText: Clock.repeatSummary(modelData.repeat, d => view.weekdays[d]) || qsTr("Once")
                width: list.width
                height: R1Theme.constants.touchTargetLarge
                radius: R1Theme.radius.xl
                color: ListView.isCurrentItem ? R1Theme.colors.tealHalo : R1Theme.elevation.getSurface(3)
                border.color: ListView.isCurrentItem ? R1Theme.colors.accent : "transparent"
                border.width: R1Theme.u(2)
                Column {
                    x: R1Theme.spacing.md
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: R1Theme.spacing.xs
                    Text {
                        text: alarmRow.timeText
                        color: R1Theme.colors.textPrimary
                        font.pixelSize: R1Theme.typography.sizeTitle1
                    }
                    Text {
                        text: alarmRow.repeatText
                        color: R1Theme.colors.textSecondary
                        font.pixelSize: R1Theme.typography.sizeFootnote
                    }
                }
                MouseArea {
                    width: alarmToggle.x
                    height: parent.height
                    onClicked: view.edit(index)
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Edit alarm, %1, %2").arg(alarmRow.timeText).arg(alarmRow.repeatText)
                    Accessible.onPressAction: view.edit(index)
                }
                Action {
                    id: alarmToggle
                    anchors.right: parent.right
                    anchors.rightMargin: R1Theme.spacing.sm
                    anchors.verticalCenter: parent.verticalCenter
                    width: R1Theme.u(100)
                    primary: modelData.enabled
                    label: primary ? qsTr("On") : qsTr("Off")
                    checkable: true
                    checked: modelData.enabled
                    Accessible.name: qsTr("Alarm %1, %2").arg(alarmRow.timeText).arg(label)
                    enabled: modelData.enabled || view.shell.clockSet
                    onClicked: {
                        const rows = view.shell.alarms.slice();
                        rows[index] = Schedule.schedule(modelData.time, modelData.repeat, !modelData.enabled, view.shell.now);
                        view.shell.storeAlarms(rows);
                    }
                }
            }
        }
    }
    Column {
        width: parent.width
        visible: view.editIndex !== -2
        spacing: R1Theme.spacing.sm
        Text {
            text: view.editIndex === -1 ? qsTr("New alarm") : qsTr("Edit alarm")
            font.pixelSize: R1Theme.typography.sizeTitle3
            color: R1Theme.colors.textPrimary
            Accessible.role: Accessible.Heading
        }
        Row {
            spacing: R1Theme.spacing.sm
            Repeater {
                model: 2
                Column {
                    required property int index
                    spacing: R1Theme.spacing.xs
                    function change(n) {
                        if (index === 0)
                            view.hour = (view.hour + 24 + n) % 24;
                        else
                            view.minute = (view.minute + 60 + n) % 60;
                    }
                    Action {
                        width: view.halfWidth
                        label: index === 0 ? qsTr("+ Hour") : qsTr("+ Minute")
                        onClicked: parent.change(1)
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        font.pixelSize: R1Theme.typography.sizeTitle1
                        color: R1Theme.colors.accent
                        text: parent.index ? Clock.pad2(view.minute) : Qt.formatTime(new Date(2026, 0, 1, view.hour, 0), view.shell.twelveHour ? "h AP" : "HH")
                    }
                    Action {
                        width: view.halfWidth
                        label: "−"
                        onClicked: parent.change(-1)
                        Accessible.name: parent.index === 0 ? qsTr("Hour down") : qsTr("Minute down")
                    }
                }
            }
        }
        Text {
            text: view.days.length ? qsTr("Repeat") : qsTr("Once")
            color: R1Theme.colors.textPrimary
            font.pixelSize: R1Theme.typography.sizeBody
        }
        Row {
            id: dayRow
            spacing: R1Theme.spacing.xs
            Repeater {
                model: view.weekdays
                Action {
                    required property int index
                    required property string modelData
                    width: (view.width - 6 * dayRow.spacing) / 7
                    label: modelData
                    primary: view.days.includes(index)
                    checkable: true
                    checked: primary
                    Accessible.name: view.weekdayNames[index]
                    onClicked: view.days = Clock.toggleDay(view.days, index)
                }
            }
        }
        Row {
            spacing: R1Theme.spacing.sm
            Action {
                width: view.halfWidth
                label: qsTr("Cancel")
                onClicked: view.editIndex = -2
            }
            Action {
                width: view.halfWidth
                label: qsTr("Save")
                primary: true
                onClicked: view.save()
            }
        }
        Action {
            visible: view.editIndex >= 0
            width: parent.width
            label: qsTr("Delete alarm")
            onClicked: if (view.shell.storeAlarms(view.shell.alarms.filter((_, i) => i !== view.editIndex)))
                view.editIndex = -2
        }
    }
}
