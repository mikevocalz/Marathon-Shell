import QtQuick

Column {
    id: panel
    property var target: null
    property bool multiline: false
    property bool shifted: false
    property bool symbols: false
    readonly property var letters: board.keyRows
    readonly property var rows: symbols ? ["1234567890", "@#$%&-+()", ".,?!:;/"] : letters
    readonly property real keyWidth: (width - 36) / 10
    readonly property real keyHeight: (height - 12) / 4
    spacing: 4
    visible: !!target
    function press(key) {
        if (!target) return
        if (key === "Done") {
            target.focus = false
            return
        }
        if (key === "Shift") {
            shifted = !shifted
            return
        }
        if (key === "123" || key === "ABC") {
            symbols = !symbols
            return
        }
        const start = target.selectionStart, end = target.selectionEnd
        if (key === "⌫") {
            if (start !== end) target.remove(start, end)
            else if (start > 0) {
                const prior = target.getText(0, start)
                const last = Array.from(prior).pop()
                target.remove(start - last.length, start)
            }
            return
        }
        if (start !== end) target.remove(start, end)
        const text = key === "Space" ? " " : key === "↵" ? "\n" : key
        target.insert(start, shifted ? text.toUpperCase() : text)
        shifted = false
    }
    onTargetChanged: { shifted = false; symbols = false }
    Repeater {
        model: panel.visible ? panel.rows : []
        Row {
            id: row
            required property string modelData
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 4
            Repeater {
                model: row.modelData.split("").concat(panel.multiline && row.modelData.length === 7 ? ["↵"] : [])
                Action {
                    required property string modelData
                    width: panel.keyWidth
                    height: panel.keyHeight
                    label: panel.shifted ? modelData.toUpperCase() : modelData
                    onClicked: panel.press(label)
                }
            }
        }
    }
    Row {
        spacing: 4
        Repeater {
            model: !panel.visible ? [] : [panel.symbols ? "ABC" : "123", "Shift", "Space", "⌫", "Done"]
            Action {
                required property string modelData
                label: modelData
                width: (panel.width - 16) / 5
                height: panel.keyHeight
                primary: label === "Done" || (label === "Shift" && panel.shifted)
                onClicked: panel.press(label)
            }
        }
    }
}
