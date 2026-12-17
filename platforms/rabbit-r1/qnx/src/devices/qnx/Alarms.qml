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
    readonly property var weekdays: ["Su","Mo","Tu","We","Th","Fr","Sa"]
    function edit(i) {
        const a = shell.alarms[i]
        const t = Clock.parseTime(a ? a.time : "07:00")
        hour = t.hour
        minute = t.minute
        days = a ? a.repeat.slice() : []
        editIndex = i
    }
    function step(delta) {
        if (editIndex !== -2) minute = (minute + delta + 60) % 60
        else if (list.count) list.currentIndex = Math.max(0,Math.min(list.count-1,list.currentIndex+delta))
    }
    function select() {
        if (editIndex !== -2) save()
        else edit(list.count ? list.currentIndex : -1)
    }
    function save() {
        if (!shell.clockSet) return
        const rows = shell.alarms.slice()
        const a = Schedule.schedule(Clock.timeString(hour,minute),days,true,shell.now)
        if (editIndex < 0) rows.push(a)
        else rows[editIndex] = a
        if (shell.storeAlarms(rows)) editIndex = -2
    }
    Column {
        width: parent.width; spacing: 14
        visible: view.editIndex === -2
        Row {
            spacing: 10
            Action { label: "Back to Clock"; width: 219; height: 54; onClicked: view.shell.clockView = 0 }
            Action { label: "New alarm"; width: 219; height: 54; primary: true
                     enabled: view.shell.clockSet && list.count < 16; opacity: enabled ? 1 : 0.45; onClicked: view.edit(-1) }
        }
        Text {
            width: parent.width; wrapMode: Text.Wrap; color: "#b9cce4"; font.pixelSize: 18
            text: !view.shell.clockSet ? "Set the clock to schedule an alarm." :
                !view.shell.alarms.length ? "No alarms set" : view.shell.nextAlarm ?
                Clock.alarmIn(new Date(view.shell.nextAlarm),view.shell.now) : "All alarms off"
        }
        Action { visible: !!view.shell.snooze; label: "Cancel snooze"; height: 48; width: parent.width
                 onClicked: view.shell.commit({snooze:0}) }
        ListView {
            id: list; width: parent.width; height: view.shell.snooze ? 328 : 390
            clip: true; spacing: 10; model: view.shell.alarms
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: list.width; height: 90; radius: 12
                color: ListView.isCurrentItem ? "#204451" : "#122536"
                Column {
                    x: 16; y: 10; spacing: 4
                    Text {
                        property var hm: Clock.parseTime(modelData.time)
                        text: view.shell.formatTime(new Date(2026,0,1,hm.hour,hm.minute))
                        color: "white"; font.pixelSize: 29
                    }
                    Text {
                        text: Clock.repeatSummary(modelData.repeat,d => view.weekdays[d]) || "Once"
                        color: "#b9cce4"; font.pixelSize: 16
                    }
                }
                MouseArea { width: parent.width-120; height: parent.height; onClicked: view.edit(index) }
                Action {
                    x: parent.width-112; y: 18; width: 100; height: 54
                    primary: modelData.enabled; label: primary ? "On" : "Off"
                    enabled: modelData.enabled || view.shell.clockSet
                    onClicked: {
                        const rows = view.shell.alarms.slice()
                        rows[index] = Schedule.schedule(modelData.time,modelData.repeat,!modelData.enabled,view.shell.now)
                        view.shell.storeAlarms(rows)
                    }
                }
            }
        }
    }
    Column {
        width: parent.width; visible: view.editIndex !== -2; spacing: 14
        Text { text: view.editIndex === -1 ? "New alarm" : "Edit alarm"; font.pixelSize: 24; color: "white" }
        Row {
            spacing: 10
            Repeater {
                model: 2
                Column {
                    required property int index
                    spacing: 10
                    function change(n) {
                        if (index === 0) view.hour = (view.hour + 24 + n) % 24
                        else view.minute = (view.minute + 60 + n) % 60
                    }
                    Action { width: 219; height: 50; label: index === 0 ? "+ Hour" : "+ Minute"; onClicked: parent.change(1) }
                    Text { anchors.horizontalCenter: parent.horizontalCenter; font.pixelSize: 36; color: view.shell.mint
                           text: parent.index ? Clock.pad2(view.minute) : Qt.formatTime(new Date(2026,0,1,view.hour,0),view.shell.twelveHour ? "h AP" : "HH") }
                    Action { width: 219; height: 50; label: "−"; onClicked: parent.change(-1) }
                }
            }
        }
        Text { text: view.days.length ? "Repeat" : "Once"; color: "white"; font.pixelSize: 20 }
        Row {
            spacing: 6
            Repeater {
                model: view.weekdays
                Action {
                    required property int index
                    required property string modelData
                    width: 58; height: 52; label: modelData; primary: view.days.includes(index)
                    onClicked: view.days = Clock.toggleDay(view.days,index)
                }
            }
        }
        Row {
            spacing: 10
            Action { width: 219; height: 56; label: "Cancel"; onClicked: view.editIndex = -2 }
            Action { width: 219; height: 56; label: "Save"; primary: true; onClicked: view.save() }
        }
        Action {
            visible: view.editIndex >= 0; width: parent.width; height: 50; label: "Delete alarm"
            onClicked: if (view.shell.storeAlarms(view.shell.alarms.filter((_,i) => i !== view.editIndex))) view.editIndex = -2
        }
    }
}
