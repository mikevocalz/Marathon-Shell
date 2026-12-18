"""Offscreen R1 QML journey with a recording board, no web or hardware access."""
from pathlib import Path
import sys
from PySide6.QtCore import QUrl
from PySide6.QtGui import QGuiApplication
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
    property bool testing: true
    property bool webEngine: false
    property bool pageJs: false
    property bool fabricBrowser: true
    property var controls: null
    property var model: null
    function mountControls(root) { controls = root; return true }
    function updateControls(snapshot) { model = snapshot; return true }
    function releaseControls() { controls = null }
    function webAddress(url) { return url.startsWith("https://") }
}
""")
engine.rootContext().setContextProperty("board", board)
window = create(b"""
import QtQuick
import "../src/devices/qnx/browser"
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
    function commit(delta) { return true }
    Browser { id: browser; anchors.fill: parent; shell: win }
    function exercise() {
        browser.input.forceActiveFocus()
        browser.input.text = "atl"
        if (!browser.showMatches || board.model.matchCount !== 3) return "no results"
        if (JSON.stringify(board.model).includes("atl")) return "query leak"
        const v = board.model.revision
        board.controls.browserAction("previewMatch",v)
        if (browser.input.text !== "https://one.test/") return "preview"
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
result = window.exercise()
if result != "pass":
    raise AssertionError(result)
print("PASS R1 Qt search, stale actions, wheel, cancellation, edit and privacy")
window.close()
