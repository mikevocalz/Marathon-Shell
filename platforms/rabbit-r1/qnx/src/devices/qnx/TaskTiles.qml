pragma ComponentBehavior: Bound
import QtQuick
import "../../shell/qml/core/OverviewGrid.js" as Overview
import "../../apps/notes/NotesStore.js" as Notes
import "../../apps/calendar/CalendarLogic.js" as Calendar
import "../../apps/clock/ClockLogic.js" as Clock

// The R1 has a single Qt process. Rebuild covers from the shell's data instead
// of keeping app loaders, screenshots, camera buffers or web surfaces alive.
Item {
    id: deck
    required property var shell
    required property var timer
    required property var calculator
    readonly property var tasks: shell.openApps
    readonly property int columns: Overview.columns(width, 1)
    readonly property int rows: height < 360 ? 1 : 2
    readonly property int capacity: Overview.itemsPerPage(columns, rows)
    readonly property int pages: Overview.pageCount(tasks.length, columns, rows)
    readonly property int first: sheet * capacity
    readonly property int count: Math.min(capacity, tasks.length - first)
    readonly property int gap: 12
    readonly property bool appsSelected: cursor >= 0 && cursor === 2 * tasks.length
    property int sheet: 0
    property int cursor: -1
    readonly property var latest: shell.dataStore && tasks.includes("Notes")
                                  ? Notes.sorted(shell.dataStore.notes)[0] || null : null
    readonly property var events: shell.dataStore && tasks.includes("Calendar")
                                  ? Calendar.eventsOn(shell.dataStore.events, shell.day) : []
    readonly property var photo: shell.photos.length ? shell.photos[0] : null

    function turn(next) {
        cursor = -1
        sheet = Overview.clampPage(next, tasks.length, columns, rows)
    }
    onTasksChanged: turn(sheet)
    onCapacityChanged: turn(sheet)
    function step(direction) {
        if (!direction || !tasks.length) return
        const total = tasks.length * 2 + 1
        cursor = cursor === -1 ? (direction > 0 ? 0 : total-1) : (cursor + (direction > 0 ? 1 : -1) + total) % total
        if (!appsSelected) sheet = Overview.pageForIndex(Math.floor(cursor/2),columns,rows)
    }
    function activate() {
        if (appsSelected) { shell.toggleHome(); return }
        if (cursor < 0) return
        const name = tasks[Math.floor(cursor/2)]
        if (!name) return
        if (cursor % 2) shell.dismiss(name)
        else shell.open(name)
    }
    Grid {
        id: covers
        anchors.fill: parent
        anchors.bottomMargin: deck.pages > 1 ? 54 : 4
        columns: deck.columns
        spacing: deck.gap
        Repeater {
            model: deck.tasks.slice(deck.first, deck.first + deck.capacity)
            delegate: Rectangle {
                id: tile
                required property int index
                required property string modelData
                readonly property string app: modelData
                readonly property int stopIndex: (deck.first + index) * 2
                readonly property bool selected: deck.cursor === stopIndex
                readonly property bool closeSelected: deck.cursor === stopIndex+1
                readonly property color accent: ({
                    Notes:"#ffce64", Calendar:"#ff95ac", Calculator:"#ff846e",
                    Clock:"#ffc670", Settings:"#86cfff", Camera:"#5ce8c2", Gallery:"#c7a7ff"
                })[app] || "#52e8c5"
                width: Math.floor((covers.width - (deck.columns-1)*deck.gap)/deck.columns)
                height: Math.floor((covers.height - (deck.rows-1)*deck.gap)/deck.rows)
                color: "#172b3c"
                radius: 15
                clip: true
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Open %1").arg(app)
                Accessible.onPressAction: deck.shell.open(app)
                Item {
                    id: face
                    anchors.fill: parent
                    anchors.bottomMargin: 54
                    clip: true
                    Rectangle {
                        anchors.fill: parent
                        radius: tile.radius
                        color: tile.app === "Notes" ? "#302c23" : tile.app === "Clock" ? "#1a2d41" :
                               tile.app === "Calendar" ? "#312536" : tile.app === "Calculator" ? "#30252a" : "#102335"
                    }
                    Loader {
                        anchors.fill: parent
                        sourceComponent: tile.app === "Notes" ? noteCover :
                            tile.app === "Calculator" ? calcCover : tile.app === "Calendar" ? dateCover :
                            tile.app === "Clock" ? timeCover : tile.app === "Settings" ? settingsCover :
                            tile.app === "Browser" ? browserCover : tile.app === "Gallery" && deck.photo ? galleryCover : idleCover
                    }
                }
                Component {
                    id: noteCover
                    Column {
                        padding: 16; spacing: 9
                        Text {
                            width: parent.width-32; textFormat: Text.PlainText
                            text: deck.latest ? Notes.titleOf(deck.latest.content) || "Untitled" : "No notes"
                            font.pixelSize: 22; font.weight: Font.DemiBold; color: tile.accent
                            maximumLineCount: 2; elide: Text.ElideRight; wrapMode: Text.Wrap
                        }
                        Text {
                            width: parent.width-32; textFormat: Text.PlainText
                            text: deck.latest ? deck.latest.content.trim().split("\n").slice(1).join("\n") : ""
                            color: "#fff5df"; font.pixelSize: 17; wrapMode: Text.Wrap
                            elide: Text.ElideRight; maximumLineCount: Math.max(1,Math.floor((face.height-92)/21))
                        }
                    }
                }
                Component {
                    id: calcCover
                    Item {
                        Column {
                            anchors.centerIn: parent; width: parent.width-30; spacing: 9
                            Text {
                                width: parent.width; horizontalAlignment: Text.AlignRight
                                text: deck.calculator.currentOperator ? deck.calculator.expressionText :
                                    deck.calculator.newNumber ? deck.calculator.lastExpression : ""
                                color: tile.accent; font.pixelSize: 21; elide: Text.ElideLeft
                            }
                            Text {
                                width: parent.width; horizontalAlignment: Text.AlignRight
                                text: deck.calculator.errorText || deck.calculator.displayText
                                font.pixelSize: 46; minimumPixelSize: 16; fontSizeMode: Text.HorizontalFit
                                elide: Text.ElideLeft; color: "white"
                            }
                        }
                    }
                }
                Component {
                    id: dateCover
                    Item {
                        Column {
                            anchors.centerIn: parent; width: parent.width-32; spacing: 3
                            Text { text: Qt.formatDate(deck.shell.day,"dddd"); color: tile.accent; font.pixelSize: 19 }
                            Text { text: Qt.formatDate(deck.shell.day,"MMM d"); color: "white"; font.pixelSize: 34 }
                            Text {
                                topPadding: 8; textFormat: Text.PlainText; width: parent.width
                                text: deck.events.length ? deck.events[0].title : "No events"
                                elide: Text.ElideRight; font.pixelSize: 17; color: "#ecdae8"
                            }
                        }
                    }
                }
                Component {
                    id: timeCover
                    Item {
                        Column {
                            anchors.centerIn: parent; width: parent.width-30; spacing: 7
                            Text {
                                text: deck.timer.ticking ? "Timer" : deck.shell.clockSet ? Qt.formatDate(deck.shell.now,"ddd, MMM d") : "Clock"
                                color: tile.accent; font.pixelSize: 17
                            }
                            Text {
                                width: parent.width; color: "white"; font.pixelSize: 34
                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 16
                                text: deck.timer.ticking ? Clock.formatCountdown(Math.max(0,Math.ceil(deck.timer.duration-deck.timer.elapsed/1000))) :
                                      deck.shell.clockSet ? deck.shell.timeText : "Set time"
                            }
                        }
                    }
                }
                Component {
                    id: settingsCover
                    Item {
                        Column {
                            anchors.centerIn: parent; width: parent.width-30; spacing: 10
                            Text { color: tile.accent; font.pixelSize: 18; text: "Sound" }
                            Text { font.pixelSize: 30; color: "white"; text: deck.shell.volume ? deck.shell.volume + "%" : "Muted" }
                            Rectangle {
                                height: 6; radius: 3; width: parent.width; color: "#304759"
                                Rectangle { height: 6; radius: 3; width: parent.width * deck.shell.volume / 100; color: tile.accent }
                            }
                            Text {
                                width: parent.width; text: deck.shell.wifiLabel
                                font.pixelSize: 15; color: "#c5d6e6"; wrapMode: Text.Wrap
                            }
                        }
                    }
                }
                Component {
                    id: browserCover
                    Item {
                        Column {
                            anchors.centerIn: parent; width: parent.width-30; spacing: 9
                            Text {
                                width: parent.width; textFormat: Text.PlainText; color: "white"; font.pixelSize: 21
                                wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight
                                text: deck.shell.browserTitle || "Bookmarks"
                            }
                            Text {
                                width: parent.width; textFormat: Text.PlainText; color: "#7aa7ff"; font.pixelSize: 16
                                elide: Text.ElideRight
                                text: deck.shell.browserAddress.split("/")[2] || ""
                            }
                        }
                    }
                }
                Component {
                    id: galleryCover
                    Image {
                        anchors.margins: 8
                        source: deck.photo ? deck.photo.path : ""
                        fillMode: Image.PreserveAspectCrop
                        sourceSize: Qt.size(220,220); cache: false
                    }
                }
                Component {
                    id: idleCover
                    Item {
                        Column {
                            anchors.centerIn: parent; spacing: 10
                            Image {
                                width: 62; height: 62; anchors.horizontalCenter: parent.horizontalCenter
                                source: "../../apps/" + tile.app.toLowerCase() + "/assets/icon.svg"
                                sourceSize: Qt.size(64,64)
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: "#d9e6f0"; font.pixelSize: 16
                                text: tile.app === "Gallery" ? "No photos" : deck.shell.exposing ? "Capturing…" : "Open camera"
                            }
                        }
                    }
                }
                Rectangle { y: face.height; width: parent.width; height: 1; color: "#345065" }
                Image {
                    id: icon
                    x: 12; y: face.height+12; width: 30; height: 30
                    source: "../../apps/" + tile.app.toLowerCase() + "/assets/icon.svg"
                    sourceSize: Qt.size(40,40)
                }
                Text {
                    x: 51; y: face.height; height: 54; width: tile.width-108
                    verticalAlignment: Text.AlignVCenter
                    text: tile.app; font.weight: Font.DemiBold; font.pixelSize: 16; color: "white"
                    elide: Text.ElideRight
                }
                Rectangle {
                    anchors.fill: parent
                    color: openTap.pressed ? "#2052e8c5" : "transparent"
                    border.color: tile.selected ? deck.shell.mint : "#314658"
                    border.width: tile.selected ? 3 : 1; radius: tile.radius
                }
                MouseArea {
                    id: openTap
                    anchors.fill: parent
                    property real startX: 0
                    property real startY: 0
                    property bool tapCandidate: false
                    function inside(x, y) {
                        return contains(Qt.point(x, y)) && (y < face.height || x < tile.width - closeTarget.width)
                    }
                    onPressed: mouse => {
                        startX = mouse.x
                        startY = mouse.y
                        tapCandidate = inside(mouse.x, mouse.y)
                    }
                    onCanceled: tapCandidate = false
                    onPositionChanged: mouse => {
                        if (!inside(mouse.x, mouse.y) || Math.abs(mouse.x - startX) > 28 || Math.abs(mouse.y - startY) > 28)
                            tapCandidate = false
                    }
                    onReleased: mouse => {
                        // A canceled panel contact is released outside the window.
                        const scene = mapToItem(null, mouse.x, mouse.y)
                        if (scene.x < 0 || scene.y < 0 || scene.x >= deck.shell.width || scene.y >= deck.shell.height) return
                        const dx = mouse.x - startX, dy = mouse.y - startY
                        if (Math.abs(dx) >= 50 && Math.abs(dx) > Math.abs(dy)*1.3)
                            deck.turn(deck.sheet + (dx < 0 ? 1 : -1))
                        else if (tapCandidate && Math.abs(dx) <= 28 && Math.abs(dy) <= 28 && inside(mouse.x, mouse.y))
                            deck.shell.open(tile.app)
                    }
                }
                Rectangle {
                    id: closeTarget
                    width: 56; height: 54; x: tile.width-width; y: face.height
                    color: closeTap.pressed || tile.closeSelected ? deck.shell.mint : "transparent"
                    radius: 12
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close %1").arg(tile.app)
                    Accessible.onPressAction: deck.shell.dismiss(tile.app)
                    Text {
                        anchors.centerIn: parent; text: "×"; font.pixelSize: 32
                        color: closeTap.pressed || tile.closeSelected ? "#06252b" : "#eff8ff"
                    }
                    MouseArea {
                        id: closeTap
                        anchors.fill: parent
                        onClicked: deck.shell.dismiss(tile.app)
                    }
                }
            }
        }
    }
    Row {
        visible: deck.pages > 1
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        spacing: 12
        Action { label: "‹"; width: 74; height: 44; enabled: deck.sheet > 0; opacity: enabled ? 1 : 0.4; Accessible.name: "Previous tiles"; useTapHandler: false; onClicked: deck.turn(deck.sheet-1); MouseArea { anchors.fill: parent; onClicked: parent.clicked() } }
        Text { height: 44; width: 65; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: "white"; font.pixelSize: 17; text: (deck.sheet+1) + " / " + deck.pages }
        Action { label: "›"; width: 74; height: 44; enabled: deck.sheet < deck.pages-1; opacity: enabled ? 1 : 0.4; Accessible.name: "Next tiles"; useTapHandler: false; onClicked: deck.turn(deck.sheet+1); MouseArea { anchors.fill: parent; onClicked: parent.clicked() } }
    }
}
