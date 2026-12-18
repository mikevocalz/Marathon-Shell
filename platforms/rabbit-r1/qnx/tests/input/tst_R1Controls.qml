import QtQuick
import QtTest
import "../../src/devices/qnx" as Device
import "../../src/devices/qnx/browser" as Browser

Item {
    width: 480
    height: 640
    QtObject {
        id: board
        readonly property var keyRows: ["qwertyuiop", "asdfghjkl", "zxcvbnm"]
    }
    TextInput { id: editor; width: 300; height: 50 }
    TextInput { id: second; width: 160; height: 50; x: 300 }
    Device.Action { id: action; x: 20; y: 80; label: "Settings"; width: 180; height: 56 }
    Browser.TronButton { id: web; label: "Bookmarks"; x: 260; y: 80; width: 180; height: 56 }
    SignalSpy { id: actions; target: action; signalName: "clicked" }
    SignalSpy { id: presses; target: web; signalName: "clicked" }
    Device.Keyboard {
        id: keys
        width: 448; height: 220
        x: 16; y: 375
        multiline: !urlMode
        target: editor
    }

    TestCase {
        name: "R1Controls"
        when: windowShown

        function keyFor(item, label) {
            if (item.visible && item.label === label && item.width > 0) return item
            for (const child of item.children) {
                const key = keyFor(child, label)
                if (key) return key
            }
            return null
        }

        function button(label) {
            const key = keyFor(keys, label)
            verify(!!key, "Key " + label)
            return key
        }

        function tap(label) {
            const k = button(label)
            mouseClick(k, k.width / 2, k.height / 2, Qt.LeftButton)
        }

        function init() {
            actions.clear()
            presses.clear()
            action.enabled = true
            web.enabled = true
            editor.clear()
            second.clear()
            editor.forceActiveFocus()
            keys.rotation = 0
            keys.width = 448
            keys.height = 220
            keys.x = 16
            keys.y = 375
            keys.target = editor
            keys.urlMode = false
            keys.shifted = false
            keys.symbols = false
            wait(30)
        }

        function test_controls_data() {
            return [{tag:"shell", item:action, spy:actions}, {tag:"Shuri", item:web, spy:presses}]
        }

        function test_controls(data) {
            const item = data.item
            mousePress(item, 75, 25)
            mouseMove(item, 94, 29)
            mouseRelease(item, 94, 29)
            compare(data.spy.count, 1, "Small movement within the button")
            mousePress(item, 80, 20)
            mouseMove(item, 80, 110)
            mouseRelease(item, 80, 110)
            compare(data.spy.count, 1, "Drag outside")
            item.enabled = false
            mouseClick(item, 90, 25)
            compare(data.spy.count, 1, "Disabled button")
        }

        function test_keyboard_data() {
            return [{tag:"portrait"}, {tag:"rotated Notes", turned:true},
                    {tag:"rotated address", turned:true, address:true}]
        }

        function test_keyboard(data) {
            keys.urlMode = !!data.address
            if (data.turned) {
                keys.rotation = -90
                keys.width = 608
                keys.x = -64
                keys.y = 210
            }
            wait(40)
            let expected = ""
            for (const c of "qwertyuiopasdfghjklzxcvbnm") {
                tap(c)
                expected += c
                compare(editor.text, expected)
            }
            tap("Shift")
            tap("A")
            tap("Space")
            tap("123")
            for (const c of "1234567890@#$%&-+().,?!:;/") tap(c)
            expected += "A 1234567890@#$%&-+().,?!:;/"
            compare(editor.text, expected)
            tap("ABC")
            if (data.address) {
                tap("/")
                tap(".")
                expected += "/."
            } else {
                // TextInput used as an editor still receives the newline.
                tap("↵")
                expected += "\n"
            }
            compare(editor.text, expected)
            tap("⌫")
            compare(editor.text, expected.slice(0,-1))
            tap("Done")
            verify(!editor.activeFocus)
        }

        function test_drag_cancel() {
            const k = button("q")
            mousePress(k, 20, 20)
            mouseMove(k, 96, 23)
            mouseMove(k, 20, 22)
            mouseRelease(k, 20, 22)
            compare(editor.text, "")
        }

        function test_target_change() {
            const k = button("q")
            mousePress(k, 20, 20)
            keys.target = second
            mouseRelease(k, 20, 20)
            compare(editor.text, "")
            compare(second.text, "")
        }

        function test_selection_and_surrogate() {
            editor.text = "x😀z"
            editor.select(3,4)
            tap("⌫")
            compare(editor.text, "x😀")
            tap("⌫")
            compare(editor.text, "x")
            editor.selectAll()
            tap("w")
            compare(editor.text, "w")
        }

        function test_hide_while_deleting() {
            editor.text = "abcdef"
            editor.cursorPosition = 6
            const k = button("⌫")
            const pt = k.mapToItem(editor, 25, 22)
            mousePress(k,25,22)
            keys.target = null
            wait(470)
            mouseRelease(editor,pt.x,pt.y)
            compare(editor.text, "abcdef")
            verify(!keys.repeating)
        }

        function test_delete_repeat() {
            editor.text = "abcdefghij"
            editor.cursorPosition = 10
            const k = button("⌫")
            mousePress(k, 25, 22)
            wait(590)
            verify(editor.length < 10 && editor.length > 0)
            const atLift = editor.text
            mouseRelease(k, 25, 22)
            wait(180)
            compare(editor.text, atLift)
            verify(!keys.repeating)
        }
    }
}
