pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: panel
    property var target: null
    property bool multiline: false
    property bool urlMode: false
    property bool shifted: false
    property bool symbols: false
    readonly property var letters: board.keyRows
    readonly property var rows: symbols ? ["1234567890", "@#$%&-+()", ".,?!:;/"] : letters
    readonly property real keyWidth: width / 10
    readonly property real keyHeight: height / 4
    readonly property bool repeating: repeatKey.running
    property var heldTarget: null
    property bool erased: false
    visible: !!target
    function press(key) {
        if (!target)
            return;
        if (key === "Done") {
            target.focus = false;
            return;
        }
        if (key === "Shift") {
            shifted = !shifted;
            return;
        }
        if (key === "123" || key === "ABC") {
            symbols = !symbols;
            return;
        }
        const start = target.selectionStart, end = target.selectionEnd;
        if (key === "⌫") {
            if (start !== end)
                target.remove(start, end);
            else if (start > 0) {
                const pair = target.getText(Math.max(0, start - 2), start);
                // QML text positions are UTF-16 offsets. Qt's JS iterator may
                // split a surrogate pair when iterating the text as an array.
                const high = pair.charCodeAt(0), low = pair.charCodeAt(1);
                const paired = high >= 0xd800 && high <= 0xdbff && low >= 0xdc00 && low <= 0xdfff;
                target.remove(start - (paired ? 2 : 1), start);
            }
            return;
        }
        const text = key === "Space" ? " " : key === "↵" ? "\n" : key;
        if (target.maximumLength !== undefined && target.length - (end - start) + text.length > target.maximumLength)
            return;
        if (start !== end)
            target.remove(start, end);
        target.insert(start, shifted && text.length === 1 ? text.toUpperCase() : text);
        target.cursorPosition = start + text.length;
        shifted = false;
    }
    function releaseHeld() {
        repeatKey.stop();
        heldTarget = null;
    }
    onVisibleChanged: if (!visible)
        releaseHeld()
    onTargetChanged: {
        releaseHeld();
        shifted = false;
        symbols = false;
    }
    Timer {
        id: repeatKey
        interval: panel.erased ? 92 : 420
        repeat: true
        onTriggered: {
            if (!panel.heldTarget || panel.heldTarget !== panel.target) {
                panel.releaseHeld();
                return;
            }
            panel.erased = true;
            panel.press("⌫");
        }
    }
    component Key: Item {
        id: control
        required property string label
        property bool special: false
        readonly property bool accent: label === "Done" || (label === "Shift" && panel.shifted)
        height: panel.keyHeight
        Accessible.role: Accessible.Button
        Accessible.name: label === "⌫" ? qsTr("Backspace") : label === "↵" ? qsTr("Return") : label === "Space" ? qsTr("Space") : label === "Shift" ? qsTr("Shift") : label === "Done" ? qsTr("Done") : label
        Accessible.checkable: label === "Shift"
        Accessible.checked: label === "Shift" && panel.shifted
        Accessible.onPressAction: if (enabled && visible)
            panel.press(label)
        Rectangle {
            anchors.fill: parent
            anchors.margins: R1Theme.u(2)
            radius: R1Theme.radius.xl
            color: pointer.pressed ? R1Theme.colors.marathonTealBright : control.accent ? R1Theme.colors.accent : R1Theme.elevation.getSurface(control.special ? 3 : 5)
            Text {
                anchors.centerIn: parent
                width: Math.min(implicitWidth, parent.width - R1Theme.spacing.xs)
                horizontalAlignment: Text.AlignHCenter
                text: control.label
                color: pointer.pressed || control.accent ? R1Theme.colors.textOnAccent : R1Theme.colors.textPrimary
                font.pixelSize: control.label.length > 1 ? R1Theme.typography.sizeBody : R1Theme.typography.sizeTitle3
                font.weight: Font.Medium
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: R1Theme.typography.sizeFootnote
            }
        }
        MouseArea {
            id: pointer
            anchors.fill: parent
            preventStealing: true
            onPressed: {
                panel.erased = false;
                panel.heldTarget = panel.target;
                if (control.label === "⌫")
                    repeatKey.restart();
            }
            onCanceled: panel.releaseHeld()
            onPositionChanged: mouse => {
                if (mouse.x < -12 || mouse.y < -12 || mouse.x > width + 12 || mouse.y > height + 12)
                    panel.releaseHeld();
            }
            onReleased: mouse => {
                const once = !!panel.heldTarget && panel.heldTarget === panel.target && !panel.erased;
                panel.releaseHeld();
                if (once && mouse.x >= -12 && mouse.y >= -12 && mouse.x <= width + 12 && mouse.y <= height + 12)
                    panel.press(control.label);
            }
        }
    }
    Repeater {
        model: panel.visible ? panel.rows : []
        // Native input may drain two taps before the next layout pass.
        // Give every replacement key its final hit box immediately.
        Item {
            id: row
            required property string modelData
            required property int index
            readonly property var labels: modelData.split("").concat(panel.multiline && modelData.length === 7 ? ["↵"] : [])
            x: (panel.width - width) / 2
            y: index * panel.keyHeight
            width: labels.length * panel.keyWidth
            height: panel.keyHeight
            Repeater {
                model: row.labels
                Key {
                    required property string modelData
                    required property int index
                    x: index * width
                    width: panel.keyWidth
                    label: panel.shifted ? modelData.toUpperCase() : modelData
                }
            }
        }
    }
    Item {
        id: bottom
        y: 3 * panel.keyHeight
        height: panel.keyHeight
        width: panel.width
        readonly property var offsets: panel.urlMode ? [0, 1.25, 2.6, 3.6, 6, 7, 8.4, 10] : [0, 2, 4, 6, 8, 10]
        Repeater {
            model: !panel.visible ? [] : panel.urlMode ? [panel.symbols ? "ABC" : "123", "Shift", "/", "Space", ".", "⌫", "Done"] : [panel.symbols ? "ABC" : "123", "Shift", "Space", "⌫", "Done"]
            Key {
                required property string modelData
                required property int index
                label: modelData
                special: true
                x: bottom.offsets[index] * panel.keyWidth
                width: (bottom.offsets[index + 1] - bottom.offsets[index]) * panel.keyWidth
            }
        }
    }
}
