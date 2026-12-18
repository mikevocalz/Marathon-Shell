"""Offscreen R1 QML journey with a recording board, no web or hardware access."""
from pathlib import Path
import sys
from PySide6.QtCore import QUrl
from PySide6.QtGui import QGuiApplication, QAccessible, QAccessibleActionInterface
from PySide6.QtQuick import QQuickItem
from PySide6.QtQml import QQmlComponent, QQmlEngine

app = QGuiApplication(sys.argv)
engine = QQmlEngine()
base = Path(__file__).resolve().with_name("SearchHarness.qml")


def create(source):
    component = QQmlComponent(engine, engine)
    component.setData(source, QUrl.fromLocalFile(str(base)))
    if component.isError():
        raise RuntimeError(component.errorString())
    return component.create()


board = create(b"""
import QtQuick
QtObject {
    readonly property var keyRows: ["qwertyuiop", "asdfghjkl", "zxcvbnm"]
    property bool testing: true
    property bool webEngine: false
    property bool pageJs: false
    property bool fabricBrowser: true
    property var controls: null
    property var model: null
    function mountControls(root) { controls = root; return true }
    function updateControls(snapshot) { model = snapshot; return true }
    function releaseControls() { controls = null }
    property var requests: []
    function webAddress(url) { requests.push(url); return false }
}
""")
engine.rootContext().setContextProperty("board", board)
window = create(b"""
import QtQuick
import "../src/devices/qnx/browser"
import "../src/devices/qnx" as Device
Window {
    id: win
    visible: true
    width: 480
    height: 640
    property var browserSession: null
    property var browserDrafts: ({})
    property string browserTitle: ""
    property string browserAddress: ""
    property bool clockSet: false
    property var dataStore: ({bookmarks: [
        {title:"Atlas",url:"https://one.test/"},
        {title:"Atlas",url:"https://two.test/"},
        {title:"Atlas",url:"https://three.test/"}
    ]})
    Device.Keyboard {
        id: keyboard
        width: 448
        height: 220
        anchors.bottom: parent.bottom
        target: browser.input
        urlMode: true
    }
    function typeAddress(key) { keyboard.press(key) }
    function setupKeys() {
        browser.input.forceActiveFocus()
        browser.input.text = "replace"
        browser.input.selectAll()
    }
    function value() { return browser.input.text }
    function commit(delta) { return true }
    Browser { id: browser; anchors.fill: parent; shell: win }
    function exercise() {
        browser.input.clear()
        if (!board.model.addressKeys) return "address keys not mounted"
        board.controls.browserAction("keyHttps",board.model.revision)
        if (browser.input.text !== "https://" || !board.model.addressKeys) return "prefix"
        board.controls.browserAction("keyInjected",board.model.revision)
        if (browser.input.text !== "https://") return "unregistered command"
        const before = board.model.revision
        browser.input.text = "atl"
        board.controls.browserAction("keyCom",before)
        if (browser.input.text !== "atl" || board.model.addressKeys) return "stale insertion"
        if (!browser.showMatches || board.model.matchCount !== 3) return "no results"
        if (JSON.stringify(board.model).includes("atl")) return "query leak"
        if (board.model.submitKind !== 1 || board.requests.length) return "automatic search"
        board.controls.browserAction("submitAddress",board.model.revision)
        if (board.requests.length !== 1 || !board.requests[0].endsWith("q=atl")) return "explicit search"
        const v = board.model.revision
        board.controls.browserAction("previewMatch",v)
        if (browser.input.text !== "https://one.test/" || board.model.submitKind) return "preview"
        board.controls.browserAction("submitAddress",board.model.revision)
        if (board.requests.length !== 1) return "submitted preview"
        board.controls.browserAction("acceptMatch",v)
        if (browser.busy || !browser.preview) return "stale dispatch"
        browser.wheel(-1)
        if (browser.input.text !== "https://three.test/") return "reverse wheel"
        browser.wheel(1)
        if (browser.input.text !== "https://one.test/") return "forward wheel"
        browser.back()
        if (browser.input.text !== "atl" || browser.preview) return "cancel"
        board.controls.browserAction("previewMatch",board.model.revision)
        browser.input.text = "two"
        if (browser.preview || board.model.matchCount !== 1) return "edit"
        browser.input.text = "two.test"
        if (board.model.submitKind !== 2) return "address classification"
        board.controls.browserAction("submitAddress",board.model.revision)
        if (board.requests.length !== 2 || board.requests[1] !== "https://two.test") return "explicit address"
        browser.tabAction("private")
        browser.input.forceActiveFocus()
        browser.input.text = "atl"
        if (browser.showMatches || board.model.matchCount) return "private results"
        return "pass"
    }
}
""")
for _ in range(4):
    app.processEvents()
window.setupKeys()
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
    item = action(window.contentItem(), name)
    assert isinstance(item, QQuickItem) and item.width() >= 44 and item.height() >= 44
    interface = QAccessible.queryAccessibleInterface(item)
    assert interface.role() == QAccessible.Role.Button
    assert interface.text(QAccessible.Text.Name) == label
    interface.actionInterface().doAction(QAccessibleActionInterface.pressAction())
    app.processEvents()


press("keyHttps", "Insert HTTPS prefix")
assert window.value() == "https://"
press("keyWww", "Insert www dot")
assert window.value() == "https://www."
result = window.exercise()
if result != "pass":
    raise AssertionError(result)
print("PASS R1 Qt search, stale actions, wheel, cancellation, edit and privacy")
window.close()
