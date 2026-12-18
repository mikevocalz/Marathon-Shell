.pragma library
.import "Session.js" as Session

// Invoked only by the isolated native test shell. No test page is packaged.
function check(ok, label) { if (!ok) throw Error(label) }
function step(phase, root, b, board, keyboard) {
    const snap = () => check(board.checkFrame(root), "frame")
    switch (phase) {
    case 1:
        check(!b.pageMode && b.session.tabs.length === 1 && b.session.shortcuts.length === 4, "offline start")
        snap()
        root.dial(1)
        check(b.focusIndex === 0, "history wheel focus")
        root.dial(0)
        check(b.overlay === "history", "history side click")
        b.back()
        b.input.forceActiveFocus()
        keyboard.press("https://")
        for (const key of "examle.org") keyboard.press(key)
        b.input.cursorPosition = 12
        return 2
    case 2:
        check(b.input.text === "https://examle.org" && b.input.activeFocus, "URL keyboard")
        snap()
        b.input.select(12,14)
        root.goHome()
        check(!root.page && !root.browserAddress, "draft leaked to tile")
        root.open("Calculator")
        root.goHome()
        root.open("Browser")
        return 3
    case 3:
        check(b.input.activeFocus && b.input.selectionStart === 12 && b.input.selectionEnd === 14, "resume selection")
        keyboard.press("p")
        keyboard.press("l")
        keyboard.press("e")
        check(b.input.text === "https://example.org", "resumed insertion " + b.input.text)
        b.input.cursorPosition = 10
        root.dial(1)
        check(b.input.cursorPosition === 11, "wheel caret")
        b.back()
        check(!b.editing && root.page === "Browser", "keyboard back")
        b.run("new")
        check(b.session.tabs.length === 2 && b.input.text === "", "new tab")
        b.tabAction("switch",0)
        check(b.input.text === "https://example.org" && b.input.cursorPosition === 11, "per-tab draft")
        b.input.forceActiveFocus()
        b.input.text = board.browserFixture + "start"
        root.dial(0)
        return 4
    case 4:
        if (b.message) throw Error(b.message)
        if (b.busy || !b.location) return 4
        check(b.location === board.browserFixture && root.browserTitle === "R1 first", "redirect origin")
        check(b.session.history.length === 1, "committed history")
        return 41
    case 41:
        snap()
        b.toggleSave()
        check(b.marked, "saved")
        b.notification = ""
        b.openPanel("tabs")
        return 5
    case 5:
        snap()
        b.tabAction("close",1)
        check(b.session.tabs.length === 1 && b.session.closed, "close tab")
        b.run("undo")
        check(b.session.tabs.length === 2, "undo tab")
        b.openPanel("more")
        return 6
    case 6:
        snap()
        b.panel.editShortcut(-1)
        b.panel.nameInput.text = "Reference"
        b.panel.urlInput.text = "https://example.org/"
        b.panel.saveShortcut()
        check(b.session.shortcuts.length === 5, "add shortcut")
        b.panel.editShortcut(4)
        b.panel.move(-1)
        b.panel.nameInput.text = "Changed"
        b.panel.saveShortcut()
        check(b.session.shortcuts[3].title === "Changed", "rename and reorder")
        b.panel.editShortcut(3)
        b.openPanel("remove")
        b.panel.pick(b.panel.rows[1])
        check(b.session.shortcuts.length === 4, "remove shortcut")
        b.openPanel("bookmarks")
        check(b.panel.rows.length === 1, "bookmarks sheet")
        b.run("private")
        check(b.tab.privateMode, "new private tab")
        b.visit(board.browserFixture + "second")
        return 7
    case 7:
        if (b.busy) return 7
        check(b.location.endsWith("second") && !root.browserAddress && root.browserTitle === "Private tab", "private tile")
        check(!JSON.stringify(root.dataStore).includes("second"), "private history")
        b.tabAction("close",b.session.active)
        b.openPanel("")
        b.visit(board.browserFixture+"missing")
        return 8
    case 8:
        if (b.busy) return 8
        check(!!b.message, "HTTP error")
        snap()
        b.run("reload")
        check(b.busy, "retry")
        b.run("stop")
        check(!b.busy && !!b.message, "stop")
        b.visit(board.browserFixture + "second")
        return 9
    case 9:
        if (b.busy || !b.location.endsWith("second")) return 9
        b.visit(board.browserFixture)
        return 10
    case 10:
        if (b.busy || b.location!==board.browserFixture) return 10
        b.back()
        return 11
    case 11:
        if (b.busy || !b.location.endsWith("second")) return 11
        b.run("next")
        return 12
    case 12:
        if (b.busy || b.location!==board.browserFixture) return 12
        b.openPanel("history")
        check(b.panel.rows.length >= 3, "history rows")
        b.openPanel("clear")
        b.panel.pick(b.panel.rows[1])
        check(b.session.history.length === 0 && b.current === 0, "clear history")
        root.goHome()
        root.dismiss("Browser")
        check(!root.browserSession && !Object.keys(root.browserDrafts).length, "memory release")
        root.load()
        root.open("Browser")
        return 13
    case 13:
        if (b.busy) return 13
        check(b.location === board.browserFixture && b.marked && b.session.tabs.length === 2, "session restoration")
        while (b.session.tabs.length>1) b.tabAction("close",0)
        b.tabAction("close",0)
        check(b.session.tabs.length === 1 && !b.location, "last tab")
        console.log("PASS Shuri start, draft selection, wheel, redirect, tabs, shortcuts, privacy, retry, stop, history and restoration")
        return -1
    }
    throw Error("unexpected phase")
}
