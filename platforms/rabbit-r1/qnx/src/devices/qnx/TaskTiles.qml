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
    readonly property int gap: R1Theme.spacing.sm
    // The pager row is always reserved, so covers keep one size whether the
    // deck has one page or several.
    readonly property int pagerHeight: R1Theme.constants.touchTargetMinimum
    readonly property int footerHeight: R1Theme.constants.touchTargetMinimum
    readonly property bool appsSelected: cursor >= 0 && cursor === 2 * tasks.length
    property int sheet: 0
    property int cursor: -1
    readonly property var latest: shell.dataStore && tasks.includes("Notes") ? Notes.sorted(shell.dataStore.notes)[0] || null : null
    readonly property var events: shell.dataStore && tasks.includes("Calendar") ? Calendar.eventsOn(shell.dataStore.events, shell.day) : []
    readonly property var photo: shell.photos.length ? shell.photos[0] : null

    function turn(next) {
        cursor = -1;
        sheet = Overview.clampPage(next, tasks.length, columns, rows);
    }
    onTasksChanged: turn(sheet)
    onCapacityChanged: turn(sheet)
    function step(direction) {
        if (!direction || !tasks.length)
            return;
        const total = tasks.length * 2 + 1;
        cursor = cursor === -1 ? (direction > 0 ? 0 : total - 1) : (cursor + (direction > 0 ? 1 : -1) + total) % total;
        if (!appsSelected)
            sheet = Overview.pageForIndex(Math.floor(cursor / 2), columns, rows);
    }
    function activate() {
        if (appsSelected) {
            shell.toggleHome();
            return;
        }
        if (cursor < 0)
            return;
        const name = tasks[Math.floor(cursor / 2)];
        if (!name)
            return;
        if (cursor % 2)
            shell.dismiss(name);
        else
            shell.open(name);
    }
    Grid {
        id: covers
        anchors.fill: parent
        anchors.bottomMargin: deck.pagerHeight + R1Theme.spacing.xs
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
                readonly property bool closeSelected: deck.cursor === stopIndex + 1
                readonly property string title: qsTranslate("R1Apps", app)
                // One cover surface and one accent for every app. The app is
                // named in the footer and drawn by its icon; colour does not
                // carry identity.
                readonly property color accent: R1Theme.colors.accent
                width: Math.floor((covers.width - (deck.columns - 1) * deck.gap) / deck.columns)
                height: Math.floor((covers.height - (deck.rows - 1) * deck.gap) / deck.rows)
                color: R1Theme.elevation.getSurface(4)
                radius: R1Theme.radius.xl
                clip: true
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Open %1").arg(title)
                Accessible.onPressAction: deck.shell.open(app)
                Item {
                    id: face
                    anchors.fill: parent
                    anchors.bottomMargin: deck.footerHeight
                    clip: true
                    Rectangle {
                        anchors.fill: parent
                        radius: tile.radius
                        color: R1Theme.elevation.getSurface(3)
                    }
                    Loader {
                        anchors.fill: parent
                        sourceComponent: tile.app === "Notes" ? noteCover : tile.app === "Calculator" ? calcCover : tile.app === "Calendar" ? dateCover : tile.app === "Clock" ? timeCover : tile.app === "Settings" ? settingsCover : tile.app === "Browser" ? browserCover : tile.app === "Gallery" && deck.photo ? galleryCover : idleCover
                    }
                }
                Component {
                    id: noteCover
                    Column {
                        padding: R1Theme.spacing.md
                        spacing: R1Theme.spacing.sm
                        Text {
                            id: noteTitle
                            width: parent.width - 2 * parent.padding
                            textFormat: Text.PlainText
                            text: deck.latest ? Notes.titleOf(deck.latest.content) || qsTr("Untitled") : qsTr("No notes")
                            font.pixelSize: R1Theme.typography.sizeTitle3
                            font.weight: Font.DemiBold
                            color: tile.accent
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            wrapMode: Text.Wrap
                        }
                        Text {
                            width: parent.width - 2 * parent.padding
                            textFormat: Text.PlainText
                            text: deck.latest ? deck.latest.content.trim().split("\n").slice(1).join("\n") : ""
                            color: R1Theme.colors.textSecondary
                            font.pixelSize: R1Theme.typography.sizeBody
                            wrapMode: Text.Wrap
                            elide: Text.ElideRight
                            maximumLineCount: Math.max(1, Math.floor((face.height - noteTitle.height - 2 * parent.padding - parent.spacing) / fontMetrics.lineSpacing))
                            FontMetrics {
                                id: fontMetrics
                                font.pixelSize: R1Theme.typography.sizeBody
                            }
                        }
                    }
                }
                Component {
                    id: calcCover
                    Item {
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 2 * R1Theme.spacing.md
                            spacing: R1Theme.spacing.sm
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignRight
                                text: deck.calculator.currentOperator ? deck.calculator.expressionText : deck.calculator.newNumber ? deck.calculator.lastExpression : ""
                                color: tile.accent
                                font.pixelSize: R1Theme.typography.sizeTitle3
                                elide: Text.ElideLeft
                            }
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignRight
                                text: deck.calculator.errorText || deck.calculator.displayText
                                font.pixelSize: R1Theme.typography.sizeTitle1 * 1.25
                                minimumPixelSize: R1Theme.typography.sizeBody
                                fontSizeMode: Text.HorizontalFit
                                elide: Text.ElideLeft
                                color: R1Theme.colors.textPrimary
                            }
                        }
                    }
                }
                Component {
                    id: dateCover
                    Item {
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 2 * R1Theme.spacing.md
                            spacing: R1Theme.spacing.xs
                            Text {
                                text: Qt.formatDate(deck.shell.day, "dddd")
                                color: tile.accent
                                font.pixelSize: R1Theme.typography.sizeBody
                            }
                            Text {
                                text: Qt.formatDate(deck.shell.day, "MMM d")
                                color: R1Theme.colors.textPrimary
                                font.pixelSize: R1Theme.typography.sizeTitle1
                            }
                            Text {
                                topPadding: R1Theme.spacing.sm
                                textFormat: Text.PlainText
                                width: parent.width
                                text: deck.events.length ? deck.events[0].title : qsTr("No events")
                                elide: Text.ElideRight
                                font.pixelSize: R1Theme.typography.sizeBody
                                color: R1Theme.colors.textSecondary
                            }
                        }
                    }
                }
                Component {
                    id: timeCover
                    Item {
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 2 * R1Theme.spacing.md
                            spacing: R1Theme.spacing.sm
                            Text {
                                text: deck.timer.ticking ? qsTr("Timer") : deck.shell.clockSet ? Qt.formatDate(deck.shell.now, "ddd, MMM d") : qsTr("Clock")
                                color: tile.accent
                                font.pixelSize: R1Theme.typography.sizeBody
                            }
                            Text {
                                width: parent.width
                                color: R1Theme.colors.textPrimary
                                font.pixelSize: R1Theme.typography.sizeTitle1
                                fontSizeMode: Text.HorizontalFit
                                minimumPixelSize: R1Theme.typography.sizeBody
                                text: deck.timer.ticking ? Clock.formatCountdown(Math.max(0, Math.ceil(deck.timer.duration - deck.timer.elapsed / 1000))) : deck.shell.clockSet ? deck.shell.timeText : qsTr("Set time")
                            }
                        }
                    }
                }
                Component {
                    id: settingsCover
                    Item {
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 2 * R1Theme.spacing.md
                            spacing: R1Theme.spacing.sm
                            Text {
                                color: tile.accent
                                font.pixelSize: R1Theme.typography.sizeBody
                                text: qsTr("Sound")
                            }
                            Text {
                                font.pixelSize: R1Theme.typography.sizeTitle1
                                color: R1Theme.colors.textPrimary
                                text: deck.shell.volume ? qsTr("%1%").arg(deck.shell.volume) : qsTr("Muted")
                            }
                            Rectangle {
                                // Rest at 3:1 against the cover, as in Quick settings.
                                height: R1Theme.spacing.xs
                                radius: height / 2
                                width: parent.width
                                color: R1Theme.colors.onContent(0.4)
                                Rectangle {
                                    height: parent.height
                                    radius: parent.radius
                                    width: parent.width * deck.shell.volume / 100
                                    color: tile.accent
                                }
                            }
                            Text {
                                width: parent.width
                                text: deck.shell.wifiLabel
                                font.pixelSize: R1Theme.typography.sizeFootnote
                                color: R1Theme.colors.textSecondary
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
                Component {
                    id: browserCover
                    Item {
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 2 * R1Theme.spacing.md
                            spacing: R1Theme.spacing.sm
                            Text {
                                width: parent.width
                                textFormat: Text.PlainText
                                color: R1Theme.colors.textPrimary
                                font.pixelSize: R1Theme.typography.sizeTitle3
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                                text: deck.shell.browserTitle || qsTranslate("R1Apps", "Browser")
                            }
                            Text {
                                width: parent.width
                                textFormat: Text.PlainText
                                color: tile.accent
                                font.pixelSize: R1Theme.typography.sizeFootnote
                                elide: Text.ElideRight
                                text: deck.shell.browserAddress.split("/")[2] || ""
                            }
                        }
                    }
                }
                Component {
                    id: galleryCover
                    Image {
                        anchors.margins: R1Theme.spacing.sm
                        source: deck.photo ? deck.photo.path : ""
                        fillMode: Image.PreserveAspectCrop
                        sourceSize: Qt.size(R1Theme.u(220), R1Theme.u(220))
                        cache: false
                        Accessible.ignored: true
                    }
                }
                Component {
                    id: idleCover
                    Item {
                        Column {
                            anchors.centerIn: parent
                            spacing: R1Theme.spacing.sm
                            Image {
                                width: R1Theme.constants.appIconSize
                                height: width
                                anchors.horizontalCenter: parent.horizontalCenter
                                source: tile.app === "Hub" ? "hub.svg" : "../../apps/" + tile.app.toLowerCase() + "/assets/icon.svg"
                                sourceSize: Qt.size(width, height)
                                Accessible.ignored: true
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: R1Theme.colors.textSecondary
                                font.pixelSize: R1Theme.typography.sizeBody
                                text: ["Hub", "Phone"].includes(tile.app) ? qsTranslate("R1Apps", tile.app) : tile.app === "Gallery" ? qsTr("No photos") : deck.shell.exposing ? qsTr("Capturing…") : qsTr("Open camera")
                            }
                        }
                    }
                }
                Rectangle {
                    y: face.height
                    width: parent.width
                    height: 1
                    color: R1Theme.colors.quietEdge
                }
                Image {
                    id: icon
                    x: R1Theme.spacing.sm
                    width: R1Theme.constants.iconSizeMedium
                    height: width
                    y: face.height + (deck.footerHeight - height) / 2
                    source: tile.app === "Hub" ? "hub.svg" : "../../apps/" + tile.app.toLowerCase() + "/assets/icon.svg"
                    sourceSize: Qt.size(width, height)
                    Accessible.ignored: true
                }
                Text {
                    x: icon.x + icon.width + R1Theme.spacing.sm
                    y: face.height
                    height: deck.footerHeight
                    width: closeTarget.x - x
                    verticalAlignment: Text.AlignVCenter
                    text: tile.title
                    font.weight: Font.DemiBold
                    font.pixelSize: R1Theme.typography.sizeBody
                    color: R1Theme.colors.textPrimary
                    elide: Text.ElideRight
                    Accessible.ignored: true
                }
                Rectangle {
                    anchors.fill: parent
                    color: openTap.pressed ? R1Theme.colors.tealHalo : "transparent"
                    // The edge keeps the tile's bounds at 3:1 on night.
                    border.color: tile.selected ? R1Theme.colors.accent : R1Theme.colors.onContent(0.4)
                    border.width: tile.selected ? R1Theme.u(2) : 1
                    radius: tile.radius
                }
                MouseArea {
                    id: openTap
                    anchors.fill: parent
                    property real startX: 0
                    property real startY: 0
                    property bool tapCandidate: false
                    function inside(x, y) {
                        return contains(Qt.point(x, y)) && (y < face.height || x < tile.width - closeTarget.width);
                    }
                    onPressed: mouse => {
                        startX = mouse.x;
                        startY = mouse.y;
                        tapCandidate = inside(mouse.x, mouse.y);
                    }
                    onCanceled: tapCandidate = false
                    onPositionChanged: mouse => {
                        if (!inside(mouse.x, mouse.y) || Math.abs(mouse.x - startX) > 28 || Math.abs(mouse.y - startY) > 28)
                            tapCandidate = false;
                    }
                    onReleased: mouse => {
                        // A canceled panel contact is released outside the window.
                        const scene = mapToItem(null, mouse.x, mouse.y);
                        if (scene.x < 0 || scene.y < 0 || scene.x >= deck.shell.width || scene.y >= deck.shell.height)
                            return;
                        const dx = mouse.x - startX, dy = mouse.y - startY;
                        if (Math.abs(dx) >= 50 && Math.abs(dx) > Math.abs(dy) * 1.3)
                            deck.turn(deck.sheet + (dx < 0 ? 1 : -1));
                        else if (tapCandidate && Math.abs(dx) <= 28 && Math.abs(dy) <= 28 && inside(mouse.x, mouse.y))
                            deck.shell.open(tile.app);
                    }
                }
                Rectangle {
                    id: closeTarget
                    objectName: "close-" + tile.app
                    width: R1Theme.constants.touchTargetMinimum
                    height: deck.footerHeight
                    x: tile.width - width
                    y: face.height
                    color: closeTap.pressed || tile.closeSelected ? R1Theme.colors.accent : "transparent"
                    radius: R1Theme.radius.xl
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close %1").arg(tile.title)
                    Accessible.onPressAction: deck.shell.dismiss(tile.app)
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        font.pixelSize: R1Theme.typography.sizeTitle1
                        color: closeTap.pressed || tile.closeSelected ? R1Theme.colors.textOnAccent : R1Theme.colors.textPrimary
                        Accessible.ignored: true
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
        spacing: R1Theme.spacing.sm
        Action {
            objectName: "previousTiles"
            label: "‹"
            width: R1Theme.u(74)
            height: deck.pagerHeight
            enabled: deck.sheet > 0
            opacity: enabled ? 1 : 0.4
            Accessible.name: qsTr("Previous tiles")
            useTapHandler: false
            onClicked: deck.turn(deck.sheet - 1)
            MouseArea {
                anchors.fill: parent
                onClicked: parent.clicked()
            }
        }
        Text {
            height: deck.pagerHeight
            width: R1Theme.u(65)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: R1Theme.colors.textPrimary
            font.pixelSize: R1Theme.typography.sizeBody
            text: (deck.sheet + 1) + " / " + deck.pages
            Accessible.name: qsTr("Page %1 of %2").arg(deck.sheet + 1).arg(deck.pages)
        }
        Action {
            objectName: "nextTiles"
            label: "›"
            width: R1Theme.u(74)
            height: deck.pagerHeight
            enabled: deck.sheet < deck.pages - 1
            opacity: enabled ? 1 : 0.4
            Accessible.name: qsTr("Next tiles")
            useTapHandler: false
            onClicked: deck.turn(deck.sheet + 1)
            MouseArea {
                anchors.fill: parent
                onClicked: parent.clicked()
            }
        }
    }
}
