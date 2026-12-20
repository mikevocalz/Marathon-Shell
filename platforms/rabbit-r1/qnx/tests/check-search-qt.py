"""Offscreen R1 QML journey with a recording board, no web or hardware access."""
from pathlib import Path
import sys
from PySide6.QtCore import QMetaObject, Qt, QUrl
from PySide6.QtGui import QGuiApplication, QAccessible, QAccessibleActionInterface, QInputMethodEvent
from PySide6.QtQuick import QQuickItem
from PySide6.QtQml import QQmlComponent, QQmlEngine
from PySide6.QtTest import QTest

app = QGuiApplication(sys.argv)
engine = QQmlEngine()


def check_webengine_privacy_profiles():
    browser_dir = Path(__file__).resolve().parents[1] / "src/devices/qnx/browser"
    surface = (browser_dir / "WebEngineSurface.qml").read_text()
    profiles = (browser_dir / "WebProfiles.qml").read_text()
    owner = (browser_dir / "Browser.qml").read_text()
    sheet = (browser_dir / "BrowserSheet.qml").read_text()
    assert 'profile: privateMode ? privateProfile : normalProfile' in surface
    assert 'storageName = "shuri-r1"' in profiles
    assert 'offTheRecord = false' in profiles
    assert 'persistentCookiesPolicy = WebEngineProfile.AllowPersistentCookies' in profiles
    assert 'offTheRecord = true' in profiles
    assert 'httpCacheType = WebEngineProfile.MemoryHttpCache' in profiles
    assert 'persistentCookiesPolicy = WebEngineProfile.NoPersistentCookies' in profiles
    assert profiles.count('deleteAllCookies()') == 1
    assert profiles.count('clearHttpCache()') == 1
    assert 'function clearPrivateData()' in profiles
    assert 'privateProfileComponent.createObject(profiles)' in profiles
    assert 'previous.destroy()' in profiles
    assert 'Component.onCompleted: clearPrivateData()' in profiles
    assert 'page.setSource(Qt.resolvedUrl(board.webEngine ? "WebEngineSurface.qml"' in owner
    assert 'privateMode: tab.privateMode' in owner
    assert 'normalProfile: profiles.item.normalProfile' in owner
    assert 'privateProfile: profiles.item.privateProfile' in owner
    assert 'profiles.item.clearSiteData()' in owner
    assert 'Session.hasPrivateTabs(session) && !Session.hasPrivateTabs(next)' in owner
    assert 'profiles.item.clearPrivateData()' in owner
    assert 'Cookies and cache cleared.' in owner
    assert 'Clear cookies and cache' in sheet
    assert 'Clear history, cookies and cache' in sheet
    assert 'cookies and site data' not in (owner + sheet).lower()
    assert 'data.push(item("copyLink", "Copy link"))' in sheet
    assert '!tab.privateMode && Session.safe(location)' in owner
    assert 'copyBuffer.copy()' in owner

    component = QQmlComponent(engine)
    component.loadUrl(QUrl.fromLocalFile(str(browser_dir / "WebProfiles.qml")))
    assert component.isReady(), component.errorString()
    profile_owner = component.create()
    assert profile_owner is not None
    first = profile_owner.property("privateProfile")
    assert first is not None and first.property("offTheRecord")
    assert QMetaObject.invokeMethod(profile_owner, "clearPrivateData")
    replacement = profile_owner.property("privateProfile")
    assert replacement is not None and replacement != first
    assert replacement.property("offTheRecord")
    profile_owner.deleteLater()


check_webengine_privacy_profiles()


def check_sheet_viewport():
    # Load the primitive registered by this host, including its real QML bindings.
    host = (Path(__file__).resolve().parents[1] / "src/devices/qnx/browser/react/FabricBar.cpp").read_text()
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


check_sheet_viewport()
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
    function checkWideStart() {
        const id = browser.tab.id
        const sites = action("startShortcuts")
        browser.anchors.fill = undefined
        browser.width = 1194
        browser.height = 834
        if (sites.width !== 620 || sites.x !== 287 || board.controls.width !== 620) return false
        const revision = board.model.revision
        browser.width = 834
        browser.height = 1194
        board.controls.browserAction("new",revision)
        if (browser.tab.id !== id || sites.width !== 620 || sites.x !== 107 || browser.session.tabs.length !== 1) return false
        browser.width = 480
        browser.height = 640
        return sites.width === 440 && sites.x === 20 && board.controls.width === 440
    }
    function setupKeys() {
        browser.input.forceActiveFocus()
        browser.input.text = "replace"
        browser.input.selectAll()
    }
    function tabCount() { return browser.session.tabs.length }
    function activeTab() { return browser.session.active }
    function editingAddress() { return browser.editing }
    function selectedAddress() { return browser.input.selectedText }
    function openA11yMenu() {
        browser.openPanel("more")
        return !!action("sheetA11yClose") && !!action("sheetA11yRow_0")
    }
    function firstSheetRowSelected() { return JSON.parse(board.model.sheetJson).rows[0].selected }
    function overlayName() { return browser.overlay }
    function closePanel() { browser.back() }
    function rotate() {
        const before = board.model.revision
        browser.anchors.fill = undefined
        browser.width = 400
        board.controls.browserAction("acceptMatch",before)
        return !!browser.preview && board.requests.length === 0
    }
    function value() { return browser.input.text }
    function prepare() {
        browser.input.text = "atl"
        browser.input.select(3,1)
    }
    function restored() {
        const input = browser.input
        return input.activeFocus && input.text === "atl" && input.cursorPosition === 1 && input.selectedText === "tl"
    }
    property int exits: 0
    function goHome() { exits++ }
    function commit(delta) { return true }
    Browser { id: browser; anchors.fill: parent; shell: win }
    function startPrivate() {
        browser.message = ""
        browser.input.forceActiveFocus()
        browser.input.clear()
        browser.width = 220
        board.controls.browserAction("submitAddress",board.model.revision)
        browser.input.text = "first private draft"
        const stale = board.model.revision
        browser.input.text = "second private draft"
        board.controls.browserAction("submitAddress",stale)
        return browser.tab.privateMode && board.model.addressKeys && !board.model.matchCount &&
            board.model.submitKind === 1 && !action("addressAction").visible && board.requests.length === 3 &&
            !JSON.stringify(board.model).includes("private")
    }
    function submitUrl() {
        if (board.requests.length !== 4 || !board.requests[3].endsWith("q=second%20private%20draft")) return false
        browser.input.text = "https://private.test/page"
        return board.model.submitKind === 2 && board.model.addressKeys && !JSON.stringify(board.model).includes("private")
    }
    function submitted() { return board.requests.length === 5 && board.requests[4] === browser.input.text }
    function beginRequest() {
        browser.input.focus = false
        browser.changed = false
        browser.requested = "https://private.test/secret?token=private"
        browser.busy = true
        return board.model.busy && !board.model.retry && !action("addressAction").visible &&
            !action("legacyRecovery").visible && !JSON.stringify(board.model).includes("private")
    }
    function checkRetry() {
        if (browser.busy || !board.model.retry || !browser.message ||
            action("addressAction").visible || action("legacyRecovery").visible) return false
        const stale = board.model.revision
        browser.requested = "https://private.test/next"
        board.controls.browserAction("reload",stale)
        return board.requests.length === 2 && !JSON.stringify(board.model).includes("private")
    }
    function retried() {
        return board.requests.length === 3 && board.requests[2] === browser.requested &&
            browserTitle === "Private tab" && !browserAddress
    }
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
        if (action("addressAction").visible) return "duplicate submit"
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
        browser.input.text = "atl"
        browser.matchAction("previewMatch")
        const savedSession = browser.session
        browser.session = Object.assign({},browser.session,{bookmarks:[]})
        browser.wheel(1)
        if (browser.preview || browser.input.text !== "atl" || board.requests.length !== 2) return "removed result"
        browser.session = savedSession
        if (!browser.showMatches) return "restore public results"
        const document = action("browserDocument")
        const expectedHeight = browser.restingDockY - document.y
        browser.openPanel("more")
        if (document.height !== expectedHeight) return "document collapsed under menu"
        if (document.enabled || browser.input.enabled) return "modal background still interactive"
        let panel = JSON.parse(board.model.sheetJson)
        const shortcuts = panel.rows.findIndex(row => row.label === "Edit shortcuts")
        if (panel.title !== "Menu" || shortcuts < 0) return "Tron menu model"
        board.controls.browserAction("sheetPick:" + shortcuts,board.model.revision)
        panel = JSON.parse(board.model.sheetJson)
        if (browser.overlay !== "shortcuts" || panel.title !== "Shortcuts" || board.controls.width !== browser.width || board.controls.height !== browser.height)
            return "Tron sheet dispatch"
        const staleSheet = board.model.revision
        board.controls.browserAction("sheetPick:0",staleSheet)
        const editor = JSON.parse(board.model.sheetJson)
        if (!editor.editor || editor.rows.length !== 5 || !editor.rows[0].disabled ||
            board.controls.height !== 128 || browser.overlay !== "edit") return "shortcut editor"
        if (document.height !== expectedHeight) return "document resized under editor"
        browser.panel.nameInput.text = "secret draft"
        browser.panel.urlInput.text = "https://secret.test/?q=secret"
        if (JSON.stringify(board.model).includes("secret")) return "shortcut draft crossed bridge"
        browser.wheel(1)
        if (browser.panel.selected !== 1) return "disabled wheel step"
        board.controls.browserAction("sheetPick:4",board.model.revision)
        if (!browser.panel.issue || browser.overlay !== "edit") return "unsafe shortcut accepted"
        browser.panel.nameInput.forceActiveFocus()
        if (board.model.sheetJson) return "shortcut actions over keyboard"
        browser.back()
        if (!browser.shortcutActions) return "missing actions after keyboard"
        board.controls.browserAction("sheetPick:3",board.model.revision)
        if (browser.overlay !== "shortcuts") return "editor cancellation"
        board.controls.browserAction("sheetPick:0",staleSheet)
        if (browser.overlay !== "shortcuts") return "stale shortcut action"
        const originalFirst = browser.session.shortcuts[0].url
        board.controls.browserAction("sheetPick:0",board.model.revision)
        const moveRevision = board.model.revision
        board.controls.browserAction("sheetPick:1",moveRevision)
        board.controls.browserAction("sheetPick:1",moveRevision)
        if (browser.panel.editingIndex !== 1 || browser.session.shortcuts[1].url !== originalFirst)
            return "shortcut moved twice"
        board.controls.browserAction("sheetPick:0",board.model.revision)
        if (browser.session.shortcuts[0].url !== originalFirst) return "shortcut failed to move back"
        browser.panel.nameInput.text = "Example"
        browser.panel.urlInput.text = "https://example.test/"
        board.controls.browserAction("sheetPick:4",board.model.revision)
        if (browser.overlay !== "shortcuts" || browser.session.shortcuts[0].title !== "Example")
            return "shortcut save"
        browser.openPanel("more")
        board.controls.browserAction("sheetClose",staleSheet)
        if (browser.overlay !== "more") return "stale sheet close"
        board.controls.browserAction("sheetClose",board.model.revision)
        if (browser.overlay) return "sheet close"
        if (document.height !== expectedHeight || !document.enabled || !browser.input.enabled)
            return "failed to restore document after overlay"
        const publicSession = browser.session
        const publicTabs = publicSession.tabs.slice()
        publicTabs[publicSession.active] = Object.assign({}, publicTabs[publicSession.active], {
            url: "https://copy.test/", title: "Copy", history: ["https://copy.test/"], index: 0
        })
        browser.session = Object.assign({}, publicSession, {tabs: publicTabs})
        browser.openPanel("more")
        panel = JSON.parse(board.model.sheetJson)
        const copy = panel.rows.findIndex(row => row.label === "Copy link")
        if (copy < 0) return "copy link missing"
        board.controls.browserAction("sheetPick:" + copy, board.model.revision)
        if (browser.notification !== "Link copied." || browser.overlay)
            return "copy link failed"
        browser.tabAction("private")
        browser.input.forceActiveFocus()
        browser.input.text = "atl"
        if (browser.showMatches || board.model.matchCount) return "private results"
        if (!(browser.input.inputMethodHints & Qt.ImhSensitiveData)) return "private keyboard"
        browser.back()
        browser.openPanel("more")
        if (JSON.parse(board.model.sheetJson).rows.some(row => row.label === "Copy link"))
            return "private copy link exposed"
        browser.back()
        const old = board.model.revision
        browser.openPanel("tabs")
        const tabSession = browser.session
        const pending = board.model.revision
        const tabs = tabSession.tabs.map(t => Object.assign({},t,{
            title:"secret title",url:t.privateMode ? "https://secret.test/" : "https://search.test/?q=secret"
        }))
        browser.session = Object.assign({},tabSession,{tabs:tabs})
        panel = JSON.parse(board.model.sheetJson)
        if (board.model.sheetJson.includes("secret") || board.model.sheetJson.includes("search.test") ||
            panel.rows[tabSession.active].label !== "Private tab" || panel.rows[0].label !== "Tab 1")
            return "sensitive tab label"
        browser.wheel(1)
        panel = JSON.parse(board.model.sheetJson)
        if (!panel.rows[0].selected || panel.rows.filter(row=>row.selected).length !== 1)
            return "ambiguous wheel selection"
        board.controls.browserAction("sheetRemove:0",pending)
        if (browser.session.tabs.length !== tabSession.tabs.length) return "stale sheet remove"
        browser.session = tabSession
        browser.width = 640
        browser.height = 480
        if (board.controls.width !== 640 || board.controls.height !== 480) return "landscape sheet"
        if (document.height !== browser.restingDockY - document.y) return "landscape viewport"
        browser.width = 480
        browser.height = 640
        browser.overlay = ""
        board.controls.browserAction("new",old)
        if (!browser.tab.privateMode) return "queued action survived overlay"
        board.controls.browserAction("back",board.model.revision)
        if (exits || browser.overlay || browser.editing) return "disabled back"
        return "pass"
    }
}
""")
for _ in range(4):
    app.processEvents()
assert window.checkWideStart(), "start layout must stay centered and reject a queued tap after moving"
window.setupKeys()
app.processEvents()
QTest.keyClick(window, Qt.Key_L, Qt.ControlModifier)
assert window.selectedAddress() == "replace", "Ctrl+L did not select the native address field"
before = window.tabCount()
QTest.keyClick(window, Qt.Key_T, Qt.ControlModifier)
assert window.tabCount() == before, "Ctrl+T escaped the active address editor"
QTest.keyClick(window, Qt.Key_Escape)
assert not window.editingAddress()
QTest.keyClick(window, Qt.Key_T, Qt.ControlModifier)
assert window.tabCount() == before + 1 and window.activeTab() == before
QTest.keyClick(window, Qt.Key_Tab, Qt.ControlModifier)
assert window.activeTab() == 0
QTest.keyClick(window, Qt.Key_Tab, Qt.ControlModifier | Qt.ShiftModifier)
assert window.activeTab() == before
QTest.keyClick(window, Qt.Key_W, Qt.ControlModifier)
assert window.tabCount() == before
window.closePanel()
assert not window.overlayName()
print("PASS R1 native Ctrl+L/T/W and tab cycling respect the address editor")
window.setupKeys()
app.processEvents()


def press(name, label):
    item = window.action(name)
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
assert window.value() == "https://three.test/", "up should start at the last local match"
QTest.keyClick(window, Qt.Key_Down)
assert window.value() == "https://one.test/", "wrap to first match"
assert window.rotate(), "ignore queued acceptance from the previous layout"
QTest.keyClick(window, Qt.Key_Escape)
assert window.restored(), "Escape should restore the draft, caret and selection"
result = window.exercise()
if result != "pass":
    raise AssertionError(result)
assert app.clipboard().text() == "https://copy.test/", "public link did not reach the platform clipboard"
assert window.openA11yMenu()
app.processEvents()
item = window.action("sheetA11yRow_0")
interface = QAccessible.queryAccessibleInterface(item)
assert interface.text(QAccessible.Text.Name) == "Start page"
item.forceActiveFocus()
app.processEvents()
assert window.firstSheetRowSelected()
interface = QAccessible.queryAccessibleInterface(item)
assert interface.state().selected, "focused NYC-Tron row did not expose selected state"
QTest.keyClick(window, Qt.Key_Return)
assert not window.overlayName()
assert window.openA11yMenu()
app.processEvents()
press("sheetA11yClose", "Close")
assert not window.overlayName()
assert window.beginRequest()
app.processEvents()
press("dock_stop", "Stop loading")
assert window.checkRetry()
press("dock_reload", "Try again")
assert window.retried()
assert window.startPrivate()
app.processEvents()
press("submitAddress", "Search the web")
assert window.submitUrl()
app.processEvents()
press("submitAddress", "Go to address")
assert window.submitted()
print("PASS R1 Qt search, accessible Tron sheets, stale actions, wheel, cancellation, edit, privacy and retry")
window.close()
