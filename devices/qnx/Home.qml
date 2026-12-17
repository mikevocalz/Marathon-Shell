import QtQuick
import QtQuick.Window
import "../../shell/qml/ui" as Chrome
import "../../shell/qml/components" as Shell
import "../../shell/qml/core/Clock.js" as Time
import "../../shell/qml/core/LauncherGrid.js" as GridLogic
import "../../shell/qml/core/OverviewGrid.js" as Covers
import "../../apps/calculator" as MathApp
import "../../apps/calendar/CalendarLogic.js" as Dates
import "../../apps/notes/NotesStore.js" as Notes

Window {
    id: root
    width: 720
    height: 424
    minimumWidth: 340
    minimumHeight: 360
    visible: true
    title: "Marathon"
    color: "#06121f"
    readonly property var apps: ["Notes", "Calendar", "Calculator", "Clock", "Settings"].concat(board.hasTerminal ? ["Terminal"] : [])
    property string page: ""
    property var recent: []
    property int selection: 0
    property date now: new Date()
    property date day: new Date()
    property var dataStore: null
    property string error: ""
    property int noteId: 0
    property bool editing: false
    readonly property color mint: "#52e8c5"
    readonly property string timeText: Time.format(now, dataStore ? dataStore.format : "24h")
    function load() {
        try {
            const s = JSON.parse(board.read())
            if (s.version !== 1 || !Array.isArray(s.notes) || !Array.isArray(s.events)
                    || !["12h","24h"].includes(s.format) || !Number.isSafeInteger(s.nextId)
                    || !s.notes.every(n => n && Number.isSafeInteger(n.id) && n.id > 0 && typeof n.content === "string")
                    || s.nextId < Notes.nextId(s.notes)
                    || !s.events.every(e => e && Notes.isDueDate(e.date) && typeof e.title === "string"))
                throw Error("Invalid store")
            dataStore = s
        } catch (e) {
            dataStore = null
            error = "Storage unavailable. Existing data has been preserved."
        }
    }
    function commit(change) {
        if (!dataStore)
            return false
        const next = Object.assign({}, dataStore, change)
        if (!board.save(JSON.stringify(next))) {
            error = "Could not save. Check free space and permissions."
            return false
        }
        dataStore = next
        error = ""
        return true
    }
    function saveNote() {
        if (!editing)
            return true
        const s = dataStore
        if (!noteId && !editor.text.trim()) {
            editing = false
            return true
        }
        const rows = noteId ? Notes.update(s.notes, noteId, editor.text, Date.now())
                            : Notes.create(s.notes, editor.text, Date.now(), s.nextId)
        if (!commit({notes: rows, nextId: Math.max(s.nextId, Notes.nextId(rows))}))
            return false
        editing = false
        return true
    }
    function edit(note) {
        noteId = note ? note.id : 0
        editor.text = note ? Notes.text(note) : ""
        editing = true
        editor.forceActiveFocus()
    }
    function open(name) {
        if (!saveNote())
            return
        if (name === "Terminal") {
            if (!board.terminal())
                error = "Terminal could not start."
            return
        }
        if (name && name !== "Recent")
            recent = [name].concat(recent.filter(x => x !== name))
        page = name
        canvas.forceActiveFocus()
    }
    function addEvent(title) {
        if (!dataStore || !title.trim())
            return false
        const e = {date: Dates.dateKey(day), title: title.trim(), allDay: true, time: "00:00"}
        return commit({events: dataStore.events.concat([e])})
    }
    Component.onCompleted: load()
    onClosing: close => { if (!saveNote()) close.accepted = false }
    Timer { interval: 1000; running: true; repeat: true; onTriggered: root.now = new Date() }
    MathApp.Calculator { id: calc }
    Shell.WheelNavigation {
        id: wheel
        enabled: root.page === ""
        onStepped: direction => {
            const i = GridLogic.wheelIndex(0, root.selection, root.apps.length, root.apps.length, direction)
            if (i >= 0) root.selection = i
        }
        onActivated: root.open(root.apps[root.selection])
    }
    Shortcut { sequence: "Esc"; onActivated: root.editing ? root.saveNote() : root.open("") }
    Shortcut { sequence: "Ctrl+S"; enabled: root.editing; onActivated: root.saveNote() }
    Chrome.MLightField { anchors.fill: parent; ground: "#06121f"; accent: root.mint }
    Item {
        id: canvas
        anchors.fill: parent
        anchors.margins: 16
        Row {
            spacing: 10
            Action {
                label: root.page ? "Home" : "Recent"
                onClicked: root.open(root.page ? "" : "Recent")
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.page || "Marathon"
                color: "white"
                font.pixelSize: root.width < 410 ? 18 : 24
                font.weight: Font.DemiBold
            }
        }
        Text {
            anchors.right: parent.right
            y: 9
            color: root.mint
            font.pixelSize: 17
            text: root.timeText
        }
        Item {
            id: body
            anchors.fill: parent
            anchors.topMargin: 55
            anchors.bottomMargin: (root.error ? 42 : 0) + (keyboard.visible ? keyboard.height + 6 : 0)
            Grid {
                id: grid
                visible: !root.page || root.page === "Recent"
                anchors.centerIn: parent
                columns: root.page === "Recent" ? Covers.columns(body.width, 1) : 3
                Repeater {
                    model: root.page === "Recent" ? root.recent : root.apps
                    delegate: Item {
                        required property string modelData
                        required property int index
                        width: Math.floor(body.width / grid.columns)
                        height: Math.min(166, Math.floor(body.height / Math.ceil(root.apps.length / grid.columns)))
                        Chrome.MFocusPlate {
                            anchors.fill: parent
                            anchors.margins: 3
                            accent: root.mint
                            corner: 20
                            stroke: 2
                            visible: !root.page && parent.index === root.selection
                        }
                        Image {
                            id: icon
                            width: Math.min(76, parent.height * 0.54)
                            height: width
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: (parent.height - height - 24) / 2
                            source: "../../apps/" + parent.modelData.toLowerCase() + "/assets/icon.svg"
                            sourceSize: Qt.size(100, 100)
                        }
                        Text {
                            anchors.top: icon.bottom
                            anchors.topMargin: 5
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: parent.modelData
                            font.pixelSize: 15
                            color: "white"
                        }
                        TapHandler { onTapped: root.open(parent.modelData) }
                    }
                }
            }
            Text {
                anchors.centerIn: parent
                visible: root.page === "Recent" && !root.recent.length
                text: "No recent apps"
                color: "white"
            }
            Item {
                anchors.fill: parent
                visible: root.page === "Notes" && !!root.dataStore
                Action {
                    id: noteAction
                    label: root.editing ? "Save" : "New note"
                    primary: true
                    onClicked: root.editing ? root.saveNote() : root.edit(null)
                }
                ListView {
                    anchors.fill: parent
                    anchors.topMargin: 50
                    clip: true
                    visible: !root.editing
                    model: root.dataStore ? Notes.sorted(root.dataStore.notes) : []
                    delegate: Text {
                        required property var modelData
                        width: ListView.view.width
                        height: 48
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter
                        color: "white"
                        textFormat: Text.PlainText
                        text: Notes.titleOf(modelData.content) || "Untitled"
                        font.pixelSize: 19
                        TapHandler { onTapped: root.edit(parent.modelData) }
                    }
                }
                Flickable {
                    id: scroll
                    visible: root.editing
                    anchors.fill: parent
                    anchors.topMargin: 52
                    clip: true
                    contentHeight: editor.height
                    TextEdit {
                        id: editor
                        width: scroll.width
                        height: Math.max(scroll.height, contentHeight)
                        color: "white"
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        font.pixelSize: 19
                        selectByMouse: true
                        onCursorRectangleChanged: {
                            const r = cursorRectangle
                            if (r.y < scroll.contentY) scroll.contentY = r.y
                            else if (r.y + r.height > scroll.contentY + scroll.height)
                                scroll.contentY = r.y + r.height - scroll.height
                        }
                    }
                }
            }
            Item {
                anchors.fill: parent
                visible: root.page === "Calendar" && !!root.dataStore
                Action {
                    label: "Prev"
                    onClicked: root.day = new Date(root.day.getFullYear(), root.day.getMonth(), root.day.getDate() - 1)
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 10
                    color: "white"
                    text: Qt.formatDate(root.day, "ddd, d MMM yyyy")
                    font.pixelSize: 16
                }
                Action {
                    anchors.right: parent.right
                    label: "Next"
                    onClicked: root.day = new Date(root.day.getFullYear(), root.day.getMonth(), root.day.getDate() + 1)
                }
                Rectangle {
                    y: 54
                    width: parent.width - 82
                    height: 42
                    radius: 10
                    color: "#233849"
                    TextInput {
                        id: eventName
                        anchors.fill: parent
                        anchors.margins: 10
                        clip: true
                        color: "white"
                        font.pixelSize: 17
                        maximumLength: 256
                        onAccepted: add.clicked()
                        Text { visible: !eventName.text; text: "All-day event"; color: "#b9cce4"; font: parent.font }
                    }
                }
                Action {
                    id: add
                    anchors.right: parent.right
                    y: 54
                    label: "Add"
                    primary: true
                    onClicked: if (root.addEvent(eventName.text)) eventName.clear()
                }
                ListView {
                    anchors.fill: parent
                    anchors.topMargin: 110
                    clip: true
                    model: root.dataStore ? Dates.eventsOn(root.dataStore.events, root.day) : []
                    delegate: Text {
                        required property var modelData
                        width: ListView.view.width
                        height: 42
                        color: "white"
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: modelData.title
                        font.pixelSize: 18
                    }
                }
            }
            Item {
                anchors.fill: parent
                visible: root.page === "Calculator"
                Text {
                    anchors.right: parent.right
                    text: calc.displayText
                    color: "white"
                    font.pixelSize: 34
                    width: parent.width
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideLeft
                }
                Grid {
                    y: 52
                    columns: 4
                    spacing: 5
                    Repeater {
                        model: ["C","⌫","%","÷","7","8","9","×","4","5","6","−","1","2","3","+","+/−","0",".","="]
                        Action {
                            required property string modelData
                            width: (body.width - 15) / 4
                            height: (body.height - 72) / 5
                            label: modelData
                            primary: label === "="
                            onClicked: calc.press(label)
                        }
                    }
                }
            }
            Column {
                anchors.centerIn: parent
                visible: root.page === "Clock"
                spacing: 8
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.timeText; color: "white"; font.pixelSize: Math.min(72, body.width / 5) }
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: Qt.formatDate(root.now, "dddd, d MMMM yyyy"); color: root.mint; font.pixelSize: 17 }
            }
            Column {
                visible: root.page === "Settings"
                spacing: 16
                width: parent.width
                Text { text: board.system; color: "white"; font.pixelSize: 19; width: parent.width; wrapMode: Text.Wrap }
                Text { text: root.width + " × " + root.height + "   •   Qt Quick"; color: "#b9cce4"; font.pixelSize: 16 }
                Action {
                    label: root.dataStore && root.dataStore.format === "12h" ? "Use 24-hour time" : "Use 12-hour time"
                    enabled: !!root.dataStore
                    onClicked: root.commit({format: root.dataStore.format === "12h" ? "24h" : "12h"})
                }
                Action { label: "Quit Marathon"; onClicked: root.close() }
            }
        }
        Keyboard {
            id: keyboard
            multiline: target === editor
            width: parent.width
            height: Math.min(180, Math.floor(parent.height * 0.47))
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.error ? 42 : 0
            target: editor.activeFocus && root.editing ? editor : eventName.activeFocus && root.page === "Calendar" ? eventName : null
        }
        Text {
            anchors.bottom: parent.bottom
            width: parent.width
            text: root.error
            color: "#ffbba9"
            wrapMode: Text.Wrap
        }
    }
    Timer {
        interval: 450
        running: board.testing
        onTriggered: {
            try {
                if (!root.dataStore || root.error) throw Error("initial state")
                if (!board.checkFrame(root)) throw Error("frame capture")
                wheel.activated()
                if (root.page !== "Notes") throw Error("selection")
                root.edit(null)
                editor.text = "First note\n"
                editor.cursorPosition = editor.length
                if (keyboard.letters.join("") !== "qwertyuiopasdfghjklzxcvbnm") throw Error("layout")
                keyboard.press("↵")
                if (!editor.text.endsWith("\n\n")) throw Error("line break")
                keyboard.press("⌫")
                keyboard.press("Shift")
                keyboard.press("q")
                if (!editor.text.endsWith("Q")) throw Error("touch input")
                keyboard.press("⌫")
                board.typeNote(root)
                if (!editor.text.endsWith("QNX")) throw Error("keyboard input")
                root.open("Calendar")
                if (!root.addEvent("Review") || !root.commit({format:"12h"})) throw Error("write")
                root.dataStore = null
                root.load()
                const s = root.dataStore
                if (s.notes[0].content !== "First note\nQNX" || s.nextId !== 2 || s.format !== "12h"
                        || Dates.eventsOn(s.events, root.day)[0].title !== "Review") throw Error("reload")
                root.open("")
                wheel.stepped(1)
                wheel.stepped(1)
                wheel.activated()
                if (root.page !== "Calculator") throw Error("wheel")
                for (const key of ["7","+", "5","×","3","="]) calc.press(key)
                if (Number(calc.display) !== 22) throw Error("arithmetic")
                root.open("Clock")
                root.open("Settings")
                root.open("Recent")
                if (root.recent.length !== 5 || !root.timeText || !board.system) throw Error("overview")
                if (board.terminal()) throw Error("self-test launched a process")
                root.open("")
                const before = board.read()
                if (board.save("invalid") || board.read() !== before) throw Error("invalid write")
                if (!board.save('{"version":99}')) throw Error("future store setup")
                root.load()
                if (root.dataStore || root.commit({format:"24h"}) || board.read() !== '{"version":99}')
                    throw Error("future store protection")
                console.log("PASS", board.system, "navigation, notes, calendar, preferences, calculator, clock, recent apps")
                Qt.exit(0)
            } catch (e) {
                console.error(e)
                Qt.exit(9)
            }
        }
    }
}
