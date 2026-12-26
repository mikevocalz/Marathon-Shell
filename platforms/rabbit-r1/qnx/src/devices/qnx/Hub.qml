import QtQuick
import "../../apps/calendar/CalendarLogic.js" as Dates
import "../../apps/notes/NotesStore.js" as Notes

Item {
    id: hub
    required property var shell
    required property string iconFont
    property int filter: 0
    readonly property string dayKey: Dates.dateKey(shell.now)
    readonly property var entries: {
        const entries = [];
        if (shell.callPresent)
            entries.push({
                app: "Phone",
                icon: "phone",
                title: shell.voiceLabel,
                info: qsTr("Return to Phone")
            });
        if (shell.missed)
            entries.push({
                app: "Phone",
                icon: "phone-x",
                title: qsTr("Missed calls"),
                info: String(shell.missed),
                unread: true
            });
        if (shell.clockSet && shell.nextAlarm)
            entries.push({
                app: "Clock",
                icon: "alarm",
                title: qsTr("Next alarm"),
                info: Qt.formatDateTime(new Date(shell.nextAlarm), "ddd hh:mm")
            });
        if (shell.dataStore) {
            if (shell.clockSet)
                for (const event of Dates.eventsOn(shell.dataStore.events ?? [], new Date(dayKey + "T12:00:00")))
                    entries.push({
                        app: "Calendar",
                        icon: "calendar",
                        title: event.title,
                        info: qsTr("Today")
                    });
            for (const note of Notes.sorted(shell.dataStore.notes ?? []).slice(0, 5))
                entries.push({
                    app: "Notes",
                    icon: "notepad",
                    title: Notes.titleOf(note.content) || qsTr("Untitled"),
                    info: qsTr("Recent note"),
                    note: note
                });
        }
        return entries;
    }
    function step(d) {
        feed.step(d);
    }
    Column {
        id: top
        width: parent.width
        spacing: R1Theme.spacing.xs
        Text {
            width: parent.width
            text: shell.clockSet ? Qt.formatDate(shell.now, "dddd, d MMMM") : qsTr("Set time in Clock")
            color: R1Theme.colors.accent
            font.family: R1Theme.typography.displayFace
            font.pixelSize: R1Theme.typography.sizeTitle3
            elide: Text.ElideRight
        }
        Flickable {
            width: parent.width
            height: R1Theme.constants.touchTargetMinimum
            contentWidth: filters.width
            clip: true
            flickableDirection: Flickable.HorizontalFlick
            Row {
                id: filters
                Repeater {
                    model: [qsTr("All"), qsTr("Unread"), qsTr("Phone"), qsTr("Calendar"), qsTr("Notes"), qsTr("Clock")]
                    delegate: Text {
                        required property string modelData
                        required property int index
                        text: modelData + ((index === 1 || index === 2) && shell.missed ? "  " + shell.missed : "")
                        color: hub.filter === index ? R1Theme.colors.accent : R1Theme.colors.textPrimary
                        height: R1Theme.constants.touchTargetMinimum
                        leftPadding: R1Theme.spacing.sm
                        rightPadding: R1Theme.spacing.sm
                        verticalAlignment: Text.AlignVCenter
                        font.family: R1Theme.typography.bodyFace
                        font.pixelSize: R1Theme.typography.sizeBody
                        Accessible.role: Accessible.PageTab
                        Accessible.selected: hub.filter === index
                        Accessible.onPressAction: hub.filter = index
                        TapHandler {
                            onTapped: hub.filter = parent.index
                        }
                    }
                }
            }
        }
    }
    ShellList {
        id: feed
        anchors.fill: parent
        anchors.topMargin: top.height
        iconFont: hub.iconFont
        model: hub.entries.filter(e => hub.filter === 0 || (hub.filter === 1 ? e.unread : e.app === ["", "", "Phone", "Calendar", "Notes", "Clock"][hub.filter]))
        onChosen: e => {
            if (shell.locked || shell.quickOpen || shell.alertShown || (shell.powerState & 15))
                return;
            if (e.app === "Calendar")
                shell.day = shell.now;
            shell.open(e.app);
            if (shell.page !== e.app)
                return;
            if (e.unread)
                shell.missed = 0;
            if (e.note && shell.editor)
                shell.edit(e.note);
        }
        Text {
            anchors.centerIn: parent
            visible: !feed.count
            text: hub.filter === 1 ? qsTr("Nothing unread") : qsTr("Nothing new")
            color: R1Theme.colors.textSecondary
            font.family: R1Theme.typography.bodyFace
        }
    }
}
