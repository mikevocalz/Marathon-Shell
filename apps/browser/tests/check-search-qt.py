"""Run with QT_QPA_PLATFORM=offscreen and PySide6. Test the real Qt search owner.
The bridge double records commands and models. It does not render React Native.
"""
from pathlib import Path
import sys
from PySide6.QtCore import QUrl
from PySide6.QtGui import QGuiApplication, QAccessible, QAccessibleActionInterface
from PySide6.QtQuick import QQuickItem
from PySide6.QtQml import QQmlComponent, QQmlEngine

app = QGuiApplication(sys.argv)
engine = QQmlEngine()
component = QQmlComponent(engine)
base = Path(__file__).resolve().with_name("SearchHarness.qml")
component.setData(b"""
import QtQuick
import "../components"
Window {
    id: win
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
    property string destination: ""
    property int commits: 0
    property var submissions: []
    function switchToTab(id) { currentTabIndex = id - 1 }
    function navigateTo(url) { destination = url }
    function mountSearch(root) { mounts++; return root }
    function updateSearch(host, model) { received = model; return true }
    ListModel {
        id: rows
        ListElement { tabId: 1; title: "Home"; url: "https://home.test/" }
        ListElement { tabId: 2; title: "Atlas"; url: "https://atlas.test/" }
    }
    TextInput { id: field; focus: true }
    TronMatches {
        id: surface
        width: win.width
        height: 56
        browser: win
        editor: field
        bridge: win
        onAccepted: win.commits++
        onSubmitted: text => win.submissions.push(text)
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


def action(item, name):
    if item.objectName() == name:
        return item
    for child in item.childItems():
        match = action(child, name)
        if match is not None:
            return match
    return None


def press(name, label):
    item = action(window.contentItem(), "searchAction_" + name)
    assert isinstance(item, QQuickItem) and item.width() >= 44 and item.height() >= 44
    interface = QAccessible.queryAccessibleInterface(item)
    assert interface.role() == QAccessible.Role.Button
    assert interface.text(QAccessible.Text.Name) == label
    interface.actionInterface().doAction(QAccessibleActionInterface.pressAction())
    app.processEvents()


press("review", "Review 2 matches")
assert window.previewed()
press("edit", "Edit search")
assert not window.previewed()
result = window.exercise()
if result != "pass":
    raise AssertionError(result)
print("PASS Qt search owner, isolated bridge, stale actions, private mode, navigation and width")
window.close()
