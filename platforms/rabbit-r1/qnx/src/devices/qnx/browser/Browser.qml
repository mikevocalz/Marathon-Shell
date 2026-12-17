pragma ComponentBehavior: Bound
import QtQuick
import "../../../apps/browser/BrowserLogic.js" as BrowserLogic
import "Tron.js" as Theme

Rectangle {
    id: browser
    required property var shell
    color: Theme.surfaceSunken
    radius: Theme.cardRadius
    property alias input: address
    readonly property Item documentView: surface.visible && !board.webEngine ? surface.item : null
    readonly property bool scrolling: savedView ? list.moving :
        !!surface.item && !board.webEngine && surface.item.moving
    readonly property real scrollOffset: surface.item
        ? (board.webEngine ? surface.item.scrollPosition.y : surface.item.contentY) : 0
    property string message: ""
    property bool busy: false
    property bool savedView: true
    property var history: []
    property int current: -1
    property int going: -1
    property int choice: -1
    readonly property string location: current >= 0 ? history[current] : ""
    readonly property var bookmarks: shell.dataStore && Array.isArray(shell.dataStore.bookmarks)
        ? shell.dataStore.bookmarks.filter(b => b && typeof b.title === "string" &&
            typeof b.url === "string" && board.webAddress(b.url)).slice(0,24) : []
    readonly property bool marked: BrowserLogic.isBookmarked(bookmarks,location)
    readonly property string engine: board.webEngine ? "WebEngine" : board.pageJs ? "QuickJS" : "Reader"
    function enter() {
        const result = BrowserLogic.resolveInput(address.text, "https://html.duckduckgo.com/html/?q=")
        if (!result.url) { message = result.error || "Enter a website or search"; return }
        visit(result.url)
    }
    function visit(url, index) {
        if (!board.webAddress(url)) { message = "Enter an HTTP or HTTPS address"; return }
        address.focus = false
        if (!surface.item) { message = "Page renderer unavailable"; return }
        if (busy) surface.item.stop()
        going = index === undefined ? -1 : index
        message = ""
        busy = true
        choice = -1
        address.text = url
        savedView = false
        surface.item.navigate(url)
    }
    function arrived(url,title) {
        if (!board.webAddress(url)) { rejected("This address is unavailable."); return }
        if (going >= 0) {
            current = going
            const copy = history.slice()
            copy[current] = url
            history = copy
        } else if (location !== url) {
            history = history.slice(0,current+1).concat([url]).slice(-24)
            current = history.length-1
        }
        going = -1
        busy = false
        message = ""
        address.text = url
        shell.browserAddress = url
        shell.browserTitle = (title || BrowserLogic.displayHost(url)).slice(0,96)
    }
    function rejected(reason) {
        busy = false
        going = -1
        message = reason
    }
    function toggleSave() {
        if (!location) return
        if (!marked && bookmarks.length >= 24) { message = "Remove a bookmark to make room."; return }
        const entries = marked ? BrowserLogic.removeBookmark(bookmarks,location) :
            BrowserLogic.addBookmark(bookmarks,location,shell.browserTitle,Date.now())
        if (!shell.commit({bookmarks:entries})) message = "Could not update bookmarks"
    }
    function wheel(step) {
        if (!savedView && surface.item) surface.item.step(step)
        else if (bookmarks.length) {
            choice = Math.max(0,Math.min(bookmarks.length-1,choice+step))
            list.positionViewAtIndex(choice,ListView.Contain)
        }
    }
    function select() {
        if (address.activeFocus) enter()
        else if (savedView && choice >= 0 && choice < bookmarks.length) visit(bookmarks[choice].url)
        else shell.goHome()
    }
    Component.onCompleted: if (shell.browserAddress) visit(shell.browserAddress)
    Row {
        id: bar
        x: 8; y: 8; width: parent.width-16; height: 50; spacing: 8
        Rectangle {
            width: parent.width - go.width - 8; height: parent.height
            radius: Theme.controlRadius; color: Theme.surfaceRaised
            border.color: address.activeFocus ? Theme.focus : Theme.border
            border.width: address.activeFocus ? 2 : Theme.borderWidth
            Text {
                x: 12; anchors.verticalCenter: parent.verticalCenter
                color: Theme.textMuted; text: "Search or enter address"; font.pixelSize: 17
                visible: !address.text && !address.activeFocus
            }
            TextInput {
                id: address
                anchors.fill: parent; anchors.margins: 10
                verticalAlignment: TextInput.AlignVCenter; clip: true
                color: Theme.text; font.pixelSize: 17
                selectionColor: Theme.primary; selectedTextColor: Theme.onPrimary
                selectByMouse: true; maximumLength: 2048
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                Accessible.name: "Search or enter address"
                onAccepted: browser.enter()
                onActiveFocusChanged: if (activeFocus) selectAll()
            }
        }
        TronButton {
            id: go
            width: 78; height: 50; primary: true; label: browser.busy ? "Stop" : "Go"
            onClicked: {
                if (browser.busy) { surface.item.stop(); browser.rejected("Loading stopped") }
                else browser.enter()
            }
        }
    }
    Item {
        id: tools
        x: 8; y: bar.y + bar.height+8; width: parent.width-16; height: 46
        readonly property var model: ({
            busy: browser.busy, back: browser.current>0, next: browser.current+1<browser.history.length,
            page: !!browser.location, saved: browser.savedView, marked: browser.marked,
            canSave: !!browser.location && !browser.message
        })
        function run(action) {
            if (model.busy) return
            if (action === "back" && model.back) browser.visit(browser.history[browser.current-1],browser.current-1)
            if (action === "next" && model.next) browser.visit(browser.history[browser.current+1],browser.current+1)
            if (action === "reload" && model.page) browser.visit(browser.location,browser.current)
            if (action === "save" && model.canSave) browser.toggleSave()
            if (action === "saved") {
                address.focus=false
                browser.message=""
                browser.savedView = !browser.location || !browser.savedView
            }
        }
        Item {
            id: fabric
            anchors.fill: parent
            visible: board.fabricBrowser
            property bool mounted: false
            property bool error: false
            function browserAction(action) { if (visible && mounted) tools.run(action) }
            function start() {
                if (!board.fabricBrowser || mounted) return
                mounted=board.mountControls(fabric)
                error=!mounted || !board.updateControls(tools.model)
            }
            Component.onCompleted: if (board.fabricBrowser) Qt.callLater(start)
            Component.onDestruction: if (mounted) board.releaseControls()
            Connections {
                target: tools
                function onModelChanged() {
                    if (fabric.mounted) fabric.error=!board.updateControls(tools.model)
                }
            }
            Text {
                visible: fabric.error
                anchors.centerIn: parent
                color: Theme.danger; font.pixelSize: 16
                text: "Browser controls unavailable"
            }
        }
        Row {
            anchors.fill: parent; spacing: 6
            visible: !board.fabricBrowser
            TronButton { width: 65; label: "Back"; enabled: !tools.model.busy && tools.model.back; onClicked: tools.run("back") }
            TronButton { width: 65; label: "Next"; enabled: !tools.model.busy && tools.model.next; onClicked: tools.run("next") }
            TronButton { width: 77; label: "Reload"; enabled: !tools.model.busy && tools.model.page; onClicked: tools.run("reload") }
            TronButton { width: 88; label: tools.model.marked ? "Unsave" : "Save"; enabled: !tools.model.busy && tools.model.canSave; onClicked: tools.run("save") }
            TronButton { width: parent.width-319; label: tools.model.saved && tools.model.page ? "Page" : "Saved"; enabled: !tools.model.busy; onClicked: tools.run("saved") }
        }
    }
    Text {
        id: status
        x: 12; width: parent.width-24; y: tools.y+tools.height+12
        textFormat: Text.PlainText; elide: Text.ElideRight
        text: browser.busy ? "Loading…" : browser.savedView ? "Bookmarks" :
            (browser.location.startsWith("http:") ? "Not secure    " : "") + BrowserLogic.displayHost(browser.location)
        rightPadding: 96; color: browser.location.startsWith("http:") && !browser.savedView ? Theme.danger : Theme.text
        font.pixelSize: 19; font.weight: Font.DemiBold
    }
    Text { anchors.right: parent.right; anchors.rightMargin: 12; y: status.y+2; text: browser.engine; color: Theme.accent; font.pixelSize: 15 }
    Item {
        anchors.fill: parent; anchors.topMargin: status.y + status.height + 8
        anchors.bottomMargin: 6; anchors.leftMargin: 4; anchors.rightMargin: 4
        clip: true
        Loader {
            id: surface
            anchors.fill: parent
            source: board.webEngine ? "WebEngineSurface.qml" : "ReaderSurface.qml"
            visible: !browser.savedView && !browser.message && !browser.busy
        }
        Connections {
            target: surface.item
            function onLoaded(address,title) { browser.arrived(address,title) }
            function onFailed(message) { browser.rejected(message) }
            function onFollow(address) { browser.visit(address) }
        }
        ListView {
            id: list
            anchors.fill: parent; spacing: 6
            visible: browser.savedView && !browser.message && browser.bookmarks.length>0
            model: browser.bookmarks
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: list.width; height: 68; radius: Theme.controlRadius
                color: Theme.surfaceRaised; border.color: browser.choice === index ? Theme.focus : "transparent"
                Column {
                    x: 12; width: parent.width-76; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                    Text { width: parent.width; textFormat: Text.PlainText; elide: Text.ElideRight; text: modelData.title; color: Theme.text; font.pixelSize: 17 }
                    Text { width: parent.width; textFormat: Text.PlainText; elide: Text.ElideRight; text: BrowserLogic.displayHost(modelData.url); color: Theme.textMuted; font.pixelSize: 15 }
                }
                MouseArea { anchors.fill: parent; anchors.rightMargin: 58; onClicked: browser.visit(parent.modelData.url) }
                TronButton {
                    width: 50; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                    label: "×"; Accessible.name: "Remove bookmark"
                    onClicked: browser.shell.commit({bookmarks:BrowserLogic.removeBookmark(browser.bookmarks,parent.modelData.url)})
                }
            }
        }
        Column {
            anchors.centerIn: parent
            width: parent.width-40; spacing: 12
            visible: !!browser.message || (browser.savedView && !browser.bookmarks.length)
            Image { anchors.horizontalCenter: parent.horizontalCenter; width: 60; height: 60; sourceSize: Qt.size(64,64); source: "../../../apps/browser/assets/icon.svg" }
            Text {
                width: parent.width; horizontalAlignment: Text.AlignHCenter; textFormat: Text.PlainText; wrapMode: Text.Wrap
                color: browser.message ? Theme.danger : Theme.text; font.pixelSize: 19
                text: browser.message || "No bookmarks yet"
            }
            Text {
                width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                color: Theme.textMuted; font.pixelSize: 16
                visible: !browser.message
                text: board.webEngine ? "Open a page and tap Save to keep it here." :
                    board.pageJs ? "Open a website or search. Some sites need a full browser." : "Reader opens text and links only."
            }
        }
    }
}
