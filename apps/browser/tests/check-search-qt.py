"""Run with QT_QPA_PLATFORM=offscreen and PySide6. Test the real Qt search owner.
The bridge double records commands and models. It does not render React Native.
"""
from pathlib import Path
import sys
from PySide6.QtCore import QCoreApplication, QEvent, QPoint, Qt, QUrl
from PySide6.QtGui import QGuiApplication, QAccessible, QAccessibleActionInterface, QInputMethodEvent
from PySide6.QtQuick import QQuickItem
from PySide6.QtQml import QQmlComponent, QQmlEngine
from PySide6.QtTest import QTest

app = QGuiApplication(sys.argv)
engine = QQmlEngine()


def check_private_profile_lifecycle():
    source = (Path(__file__).resolve().parents[1] / "components/WebLayer.qml").read_text()
    assert "property var privateProfile: null" in source
    assert "privateProfileComponent.createObject(root)" in source
    assert "previous.destroy()" in source
    assert "Component.onCompleted:" in source and "clearPrivateData()" in source
    assert "property alias privateProfile: privateProfile" not in source
    assert "id: privateProfile" not in source


def check_sheet_viewport():
    # Load the primitive registered by this host, including its real QML bindings.
    host = (Path(__file__).resolve().parents[1] / "src/ShuriSurface.cpp").read_text()
    assert 'adapter.mapComponent(QStringLiteral("ScrollView"), QStringLiteral("ScrollView"))' in host
    source = host.split('factory.registerType(QStringLiteral("ScrollView"), QByteArray(R"QML(', 1)[1].split(')QML"', 1)[0]
    primitive = QQmlComponent(engine)
    primitive.setData(source.encode(), QUrl())
    assert primitive.isReady(), primitive.errorString()
    viewport = primitive.create()
    assert viewport.clip()
    viewport.setWidth(320)
    viewport.setHeight(180)
    viewport.setProperty("contentHeight", 49 * 48)
    last = QQuickItem()
    last.setParentItem(viewport.property("contentItem"))
    last.setY(48 * 48)
    last.setHeight(48)
    assert last.mapToItem(viewport, 0, 0).y() > viewport.height()
    viewport.setProperty("contentY", 49 * 48 - 180)
    assert last.mapToItem(viewport, 0, 48).y() == viewport.height()


check_private_profile_lifecycle()
check_sheet_viewport()
component = QQmlComponent(engine)
base = Path(__file__).resolve().with_name("SearchHarness.qml")
component.setData(b"""
import QtQuick
import "../components"
Window {
    id: win
    function action(name) {
        function find(item) {
            if (item.objectName === name) return item
            for (const child of item.children) {
                const match = find(child)
                if (match) return match
            }
            return null
        }
        return find(win.contentItem)
    }
    width: 360
    height: 160
    visible: true
    property bool editingAddress: true
    property bool isPrivateMode: false
    property int currentTabIndex: 0
    property var currentTab: tabs.get(currentTabIndex)
    property alias tabs: rows
    property var bookmarks: [{url:"https://book.test/",title:"Atlas"}]
    property var history: []
    property var received: null
    property int mounts: 0
    property int recovered: 0
    property bool available: true
    function fail() {
        surface.width = 300
        editingAddress = false
        rows.setProperty(currentTabIndex,"loadError","private error message")
        rows.setProperty(currentTabIndex,"failedUrl","https://private.test/one")
    }
    function changeTarget() {
        const old = received.revision
        rows.setProperty(currentTabIndex,"failedUrl","https://private.test/two")
        surface.browserAction("recoverPage",old)
        return !recovered && mounts === 1
    }
    function verifyRetry() {
        return surface.recovering && received.recoveryKind === 1 && !received.matchCount &&
            !received.submitKind && !JSON.stringify(received).includes("private")
    }
    function crash() {
        surface.browserAction("recoverPage",received.revision)
        if (recovered !== 1 || surface.recovering) return false
        rows.setProperty(currentTabIndex,"loadError","")
        rows.setProperty(currentTabIndex,"isCrashed",true)
        return true
    }
    function block() {
        available = false
        surface.browserAction("recoverPage",received.revision)
        return recovered === 1 && !surface.visible
    }
    function resume() { available = true }
    function restartRecovery() {
        rows.setProperty(currentTabIndex,"isCrashed",false)
        rows.setProperty(currentTabIndex,"loadError","offline")
    }
    function editAfterRecovery() {
        editingAddress = true
        field.forceActiveFocus()
        field.text = "atlas"
        return !surface.recovering && received.recoveryKind === 0 && received.matchCount && mounts === 1
    }
    function verifyResume() { return surface.visible && mounts === 1 && received.recoveryKind === 2 }
    property string destination: ""
    property int commits: 0
    property var submissions: []
    function switchToTab(id) { currentTabIndex = id - 1 }
    function navigateTo(url) { destination = url }
    signal surfaceReleased(bool attached)
    function mountSearch(root) { mounts++; return root }
    function releaseSearch(host) { surfaceReleased(host === surface && !!host.parent) }
    function updateSearch(host, model) { received = model; return true }
    ListModel {
        id: rows
        ListElement { isLoading: false; loadError: ""; failedUrl: ""; isCrashed: false; tabId: 1; title: "Home"; url: "https://home.test/" }
        ListElement { isLoading: false; loadError: ""; failedUrl: ""; isCrashed: false; tabId: 2; title: "Atlas"; url: "https://atlas.test/" }
    }
    Item {
        id: pane
        width: 300; height: 180
        visible: surface.recovering
        RecoveryViewport {
            id: viewport
            bottomInset: surface.height
            message: details
            Column {
                id: details
                width: parent.width
                anchors.centerIn: parent
                Text {
                    width: parent.width
                    font.pixelSize: 32
                    wrapMode: Text.Wrap
                    text: "Check your connection and try again. ".repeat(6)
                }
            }
        }
    }
    function layoutCheck() {
        if (!viewport.clip || viewport.height !== pane.height - surface.height ||
            viewport.contentHeight <= viewport.height || details.y !== 0) return false
        viewport.contentY = viewport.contentHeight - viewport.height
        if (details.mapToItem(pane,0,details.height).y !== viewport.height) return false
        pane.width = 720
        pane.height = 800
        viewport.returnToBounds()
        return viewport.height === viewport.contentHeight && details.y > 0
    }
    property bool handleKeys: false
    property string closedUrl: "https://example.org/"
    property string command: ""
    function createNewTab() { command += "new" }
    function closeTab(id) { command += "close" + id }
    function reopenTab() { command += "reopen" }
    BrowserShortcuts {
        browser: win
        active: win.handleKeys
        composing: field.inputMethodComposing
        onEditAddress: win.editingAddress = true
        onDismiss: win.editingAddress = false
    }
    property string lastStart: ""
    property string panelCommand: ""
    property int panelDismissals: 0
    property int removedRow: -1
    function startPage() {
        editingAddress = false
        field.focus = false
        surface.width = 620
        surface.height = 260
        rows.setProperty(currentTabIndex,"isCrashed",false)
        rows.setProperty(currentTabIndex,"loadError","")
        rows.setProperty(currentTabIndex,"url","about:blank")
        surface.allowStart = true
    }
    function checkStart() {
        if (!surface.starting || mounts !== 1 || !received.start || received.tabCount !== 2 ||
            JSON.stringify(received).includes("private")) return false
        const stale = received.revision
        surface.width = 480
        surface.browserAction("tabs",stale)
        return !lastStart && !surface.starting
    }
    function checkKeyboard() {
        if (lastStart !== "address") return false
        lastStart = ""
        action("startAction_history").forceActiveFocus()
        return true
    }
    function leaveStart() {
        if (lastStart !== "history") return false
        lastStart = ""
        const stale = received.revision
        isPrivateMode = !isPrivateMode
        surface.browserAction("google",stale)
        rows.setProperty(currentTabIndex,"url","https://other.test/")
        surface.browserAction("newTab",stale)
        return !lastStart && !surface.visible
    }
    function openPanel() {
        surface.panelRows = [
            {action:"newTab",label:"New tab",detail:"",disabled:false},
            {action:"forward",label:"Forward",detail:"No next page",disabled:true}
        ]
        surface.panelOpen = true
    }
    function panelReady() {
        const panel = JSON.parse(received.panelJson)
        return surface.panelActive && panel.title === "Menu" && panel.rows.length === 2 && panel.rows[1].disabled
    }
    function replacePanelRows() {
        surface.panelRows = [{action:"back",label:"Back"},{action:"save",label:"Save"}]
    }
    function panelSelectionCleared() {
        return JSON.parse(received.panelJson).rows.every(row => !row.selected)
    }
    function exercisePanel() {
        const stale = received.revision
        surface.width = 500
        surface.browserAction("panelPick:0",stale)
        if (panelCommand) return false
        surface.browserAction("panelPick:1",received.revision)
        surface.browserAction("panelRemove:0",received.revision)
        if (removedRow !== -1) return false
        if (panelCommand) return false
        const live = received.revision
        surface.browserAction("panelPick:0",live)
        surface.browserAction("panelClose",live)
        if (panelCommand !== "newTab" || panelDismissals !== 1) return false
        surface.panelRows = [{action:"switch:23",tabId:23,label:"Tab",removeLabel:"Close tab"}]
        surface.panelOpen = true
        const old = received.revision
        surface.panelRows = [{action:"switch:48",tabId:48,label:"Tab",removeLabel:"Close tab"}]
        surface.browserAction("panelRemove:0",old)
        if (removedRow !== -1) return false
        surface.browserAction("panelRemove:0",received.revision)
        return removedRow === 0 && !surface.panelActive
    }
    property int dismissals: 0
    MouseArea { anchors.fill: parent; onClicked: win.dismissals++ }
    TextInput { id: field; focus: true; y: 80; Keys.forwardTo: [surface] }
    function prepare() { field.text = "atl"; field.select(3,1) }
    function rotate() {
        const before = received.revision
        surface.width = 320
        surface.browserAction("acceptMatch",before)
        return surface.reviewing && !commits && !currentTabIndex && !destination
    }
    function value() { return field.text }
    function restored() {
        return field.activeFocus && field.text === "atl" && field.cursorPosition === 1 && field.selectedText === "tl"
    }
    TronMatches {
        id: surface
        width: win.width
        height: 56
        browser: win
        editor: field
        bridge: win
        allowRecovery: win.available
        onStartAction: action => win.lastStart = action
        onRecover: tabId => {
            if (tabId === win.currentTab.tabId) win.recovered++
        }
        onAccepted: win.commits++
        onSubmitted: text => win.submissions.push(text)
        onPanelAction: action => win.panelCommand = action
        onPanelRemove: rowIndex => {
            win.removedRow = rowIndex
            panelOpen = false
        }
        onPanelDismissed: {
            win.panelDismissals++
            panelOpen = false
        }
    }
    function start() { field.text = "at" }
    function previewed() { return surface.reviewing && field.text === "https://atlas.test/" }
    function exercise() {
        field.text = "atl"
        if (!surface.visible || received.matchCount !== 2 || JSON.stringify(received).includes("atl")) return "snapshot"
        const first = received.revision
        surface.browserAction("previewMatch",first)
        if (field.text !== "https://atlas.test/" || !received.switchTab) return "preview"
        surface.browserAction("submitAddress",received.revision)
        if (submissions.length) return "preview submitted"
        surface.browserAction("acceptMatch",first)
        if (currentTabIndex || commits) return "stale action"
        surface.browserAction("cancelMatch",received.revision)
        if (field.text !== "atl") return "cancel"
        surface.browserAction("previewMatch",received.revision)
        isPrivateMode = true
        if (surface.visible || field.text !== "") return "privacy"
        field.text = "atla"
        if (received.matchCount !== 0 || received.submitKind !== 1 || JSON.stringify(received).includes("atla")) return "private results"
        surface.browserAction("previewMatch",received.revision)
        if (surface.reviewing || field.text !== "atla") return "private preview"
        const privateRevision = received.revision
        field.text = "https://private.test/"
        if (received.submitKind !== 2 || JSON.stringify(received).includes("private.test")) return "private address"
        surface.browserAction("submitAddress",privateRevision)
        if (submissions.length) return "stale submit"
        const live = received.revision
        surface.browserAction("submitAddress",live)
        surface.browserAction("submitAddress",live)
        if (submissions.length !== 1 || submissions[0] !== field.text || surface.original) return "duplicate submit"
        isPrivateMode = false
        field.text = "atlas"
        surface.browserAction("previewMatch",received.revision)
        surface.browserAction("previewMatch",received.revision)
        surface.browserAction("acceptMatch",received.revision)
        if (destination !== "https://book.test/" || commits !== 1) return "bookmark"
        field.text = "atl"
        surface.browserAction("previewMatch",received.revision)
        surface.browserAction("acceptMatch",received.revision)
        if (currentTabIndex !== 1 || commits !== 2 || mounts !== 1) return "tab switch"
        field.text = ""
        if (received.matchCount !== 1 || received.submitKind) return "starting points"
        surface.browserAction("previewMatch",received.revision)
        if (field.text !== "https://book.test/") return "recent preview"
        surface.browserAction("cancelMatch",received.revision)
        if (field.text !== "") return "restore empty query"
        surface.width = 190
        field.text = "book"
        if (surface.visible) return "undersized"
        return "pass"
    }
}
""", QUrl.fromLocalFile(str(base)))
if component.isError():
    raise RuntimeError(component.errorString())
window = component.create()
app.processEvents()
window.start()
app.processEvents()


def press(name, label):
    item = window.action("searchAction_" + name)
    assert isinstance(item, QQuickItem) and item.width() >= 44 and item.height() >= 44
    interface = QAccessible.queryAccessibleInterface(item)
    assert interface.role() == QAccessible.Role.Button
    assert interface.text(QAccessible.Text.Name) == label
    interface.actionInterface().doAction(QAccessibleActionInterface.pressAction())
    app.processEvents()


# The window filter observes pointer events before Qt delivers them to QML.
# An underlying dimmer must never close the editor before a queued action.
QTest.mouseClick(window, Qt.LeftButton, Qt.NoModifier, QPoint(80, 28))
assert window.property("dismissals") == 0, "pointer reached the address dimmer"
QTest.mouseClick(window, Qt.LeftButton, Qt.NoModifier, QPoint(80, 130))
assert window.property("dismissals") == 1, "outside dismissal blocked"
window.prepare()
app.sendEvent(window.focusObject(), QInputMethodEvent("z", []))
assert window.focusObject().property("inputMethodComposing")
composing = window.value()
QTest.keyClick(window, Qt.Key_Down)
assert window.value() == composing and window.focusObject().property("inputMethodComposing"), "review interrupted text composition"
app.sendEvent(window.focusObject(), QInputMethodEvent("", []))
window.prepare()
QTest.keyClick(window, Qt.Key_Down, Qt.ControlModifier)
assert window.value() == "atl"
QTest.keyClick(window, Qt.Key_Up)
assert window.value() == "https://book.test/", "up should start at the last local match"
QTest.keyClick(window, Qt.Key_Down)
assert window.value() == "https://atlas.test/", "wrap to first match"
assert window.rotate(), "ignore queued acceptance from the previous layout"
QTest.keyClick(window, Qt.Key_Escape)
assert window.restored(), "Escape should restore the draft, caret and selection"
press("review", "Review 2 matches")
assert window.previewed()
press("edit", "Edit search")
assert not window.previewed()
result = window.exercise()
if result != "pass":
    raise AssertionError(result)
print("PASS Qt search owner, isolated bridge, stale actions, private mode, navigation and width")
window.fail()
app.processEvents()
assert window.verifyRetry()
assert window.layoutCheck()
assert window.changeTarget()
app.processEvents()
assert window.verifyRetry()
press("recover", "Try again")
assert window.crash()
app.processEvents()
assert window.block()
window.resume()
app.processEvents()
assert window.verifyResume()
press("recover", "Reload")
assert window.property("recovered") == 2
window.restartRecovery()
app.processEvents()
QTest.keyClick(window, Qt.Key_R, Qt.ControlModifier)
QTest.keyClick(window, Qt.Key_R, Qt.ControlModifier)
assert window.property("recovered") == 3
assert window.editAfterRecovery()
QTest.keyClick(window, Qt.Key_R, Qt.ControlModifier)
assert window.property("recovered") == 3
print("PASS Qt recovery, one host, target replacement, accessible retry, crash reload and overlay exclusion")
window.startPage()
app.processEvents()
assert window.checkStart()
app.processEvents()
item = window.action("startAction_address")
assert item and item.width() == 480 and item.height() >= 44
interface = QAccessible.queryAccessibleInterface(item)
assert interface.text(QAccessible.Text.Name) == "Search or enter URL"
interface.actionInterface().doAction(QAccessibleActionInterface.pressAction())
assert window.checkKeyboard()
app.processEvents()
assert window.property("received").toVariant()["startFocus"] == 6
QTest.keyClick(window, Qt.Key_Return)
assert window.leaveStart()
print("PASS Qt start surface, resize, accessible address, keyboard, private transition and navigation")
window.openPanel()
app.processEvents()
assert window.panelReady()
item = window.action("panelA11yRow_0")
assert item and item.width() >= 44 and item.height() >= 44
interface = QAccessible.queryAccessibleInterface(item)
assert interface.role() == QAccessible.Role.Button
assert interface.text(QAccessible.Text.Name) == "New tab"
item.forceActiveFocus()
app.processEvents()
assert window.property("received").toVariant()["panelJson"].find('"selected":true') >= 0
interface = QAccessible.queryAccessibleInterface(item)
assert interface.state().selected, "focused NYC-Tron row did not expose selected state"
window.replacePanelRows()
app.processEvents()
assert window.panelSelectionCleared(), "nested NYC-Tron panel inherited a stale focused row"
item = window.action("panelA11yRow_0")
item.forceActiveFocus()
app.processEvents()
QTest.keyClick(window, Qt.Key_Return)
assert window.property("panelCommand") == "back"
window.setProperty("panelCommand", "")
item = window.action("panelA11yClose")
interface = QAccessible.queryAccessibleInterface(item)
assert interface.text(QAccessible.Text.Name) == "Close"
interface.actionInterface().doAction(QAccessibleActionInterface.pressAction())
assert window.property("panelDismissals") == 1
window.setProperty("panelDismissals", 0)
window.openPanel()
app.processEvents()
assert window.panelReady()
assert window.exercisePanel()
app.processEvents()
assert not window.property("received").toVariant()["panelJson"]
print("PASS Qt NYC-Tron panel model, screen-reader actions, stale dispatch and dismissal")
window.setProperty("currentTabIndex", 0)
window.setProperty("isPrivateMode", False)
window.setProperty("editingAddress", False)
window.setProperty("handleKeys", True)
window.requestActivate()
app.processEvents()
QTest.keyClick(window, Qt.Key_Tab, Qt.ControlModifier)
assert window.property("currentTabIndex") == 1
QTest.keyClick(window, Qt.Key_Tab, Qt.ControlModifier | Qt.ShiftModifier)
assert window.property("currentTabIndex") == 0
QTest.keyClick(window, Qt.Key_L, Qt.ControlModifier)
assert window.property("editingAddress")
QTest.keyClick(window, Qt.Key_W, Qt.ControlModifier)
assert not window.property("command")
QTest.keyClick(window, Qt.Key_Escape)
assert not window.property("editingAddress")
QTest.keyClick(window, Qt.Key_T, Qt.ControlModifier)
QTest.keyClick(window, Qt.Key_W, Qt.ControlModifier)
QTest.keyClick(window, Qt.Key_T, Qt.ControlModifier | Qt.ShiftModifier)
assert window.property("command") == "newclose1reopen", window.property("command")
window.setProperty("isPrivateMode", True)
QTest.keyClick(window, Qt.Key_T, Qt.ControlModifier | Qt.ShiftModifier)
window.setProperty("handleKeys", False)
QTest.keyClick(window, Qt.Key_W, Qt.ControlModifier)
assert window.property("command") == "newclose1reopen"
print("PASS tablet keyboard navigation, address editing, private reopen and inactive page guards")
released = []
window.surfaceReleased.connect(released.append)
window.close()
window.deleteLater()
QCoreApplication.sendPostedEvents(None, QEvent.DeferredDelete)
assert released == [True], released
print("PASS Qt surface released once before the visual parent detached")
