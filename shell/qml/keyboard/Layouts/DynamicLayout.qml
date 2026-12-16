pragma ComponentBehavior: Bound

import QtQuick
import MarathonOS.Shell
import "../../core/FoldLayout.js" as FoldLayout

Item {
    id: dynamicLayout

    property bool shifted: false
    property bool capsLock: false
    property var layoutData: null
    property string mode: "dynamic"
    property var fallbackRows: []
    property var symbolRows: []
    property bool compactKeys: false
    property var banks: FoldLayout.keyBanks(width, Constants.scaleFactor, 0, 0, compactKeys, false)
    readonly property bool rtl: mode === "dynamic" && !!layoutData && !!layoutData.rtl
    readonly property bool symbols: mode === "symbols"
    readonly property bool address: mode === "email" || mode === "url"
    readonly property real unit: Constants.scaleFactor
    readonly property real rowHeight: Math.round((compactKeys ? 49 : banks.split ? 59 : 53) * unit)
    readonly property var rows: {
        if (symbols)
            return symbolRows;
        if (mode === "dynamic" && layoutData && layoutData.rows.length)
            return layoutData.rows.map(row => row.keys);
        if (address && fallbackRows.length)
            return [fallbackRows[0], fallbackRows[1].concat([mode === "email" ? "@" : "/"]), fallbackRows[2]];
        return fallbackRows;
    }

    signal keyClicked(string text)
    signal backspaceClicked
    signal enterClicked
    signal shiftClicked
    signal spaceClicked
    signal layoutSwitchClicked(string layout)
    signal dismissClicked
    signal languageSwitchClicked

    implicitHeight: (rows.length + 1) * rowHeight + Math.round(8 * unit)
    Component.onCompleted: {
        if (LanguageManager.currentLayout)
            layoutData = JSON.parse(LanguageManager.currentLayout);
    }

    function keysFor(rowIndex, trailing) {
        const split = banks.split;
        if (rowIndex === rows.length) {
            const start = symbols ? ["ABC", ","] : address ? ["123", mode === "email" ? "_" : ":", "-"] : ["123", "emoji", ","];
            const end = address ? [".com", mode === "email" ? ".net" : "www.", ".", "enter"] : [".", "dismiss", "enter"];
            if (!split)
                return start.concat([" "], end);
            return trailing ? [" "].concat(end) : start.concat([" "]);
        }
        const row = FoldLayout.thumbRow(rows[rowIndex], split, trailing);
        if (rowIndex !== rows.length - 1)
            return row;
        const first = symbols ? ["="] : ["shift"];
        return (trailing ? [] : first).concat(row, !split || trailing ? ["backspace"] : []);
    }

    function press(value, label) {
        switch (value) {
        case "shift":
            shiftClicked();
            break;
        case "backspace":
            backspaceClicked();
            break;
        case "enter":
            enterClicked();
            break;
        case " ":
            spaceClicked();
            break;
        case "dismiss":
            dismissClicked();
            break;
        case "123":
            layoutSwitchClicked("symbols");
            break;
        case "ABC":
            layoutSwitchClicked("dynamic");
            break;
        case "emoji":
            layoutSwitchClicked("emoji");
            break;
        default:
            keyClicked(label);
        }
    }

    Repeater {
        model: dynamicLayout.banks.split ? 2 : 1

        delegate: Column {
            id: bank

            required property int index
            readonly property bool trailing: dynamicLayout.banks.split && (dynamicLayout.rtl ? index === 0 : index === 1)
            readonly property real inset: Math.round(5 * dynamicLayout.unit)

            x: index ? dynamicLayout.width - width - inset : inset
            width: Math.max(0, (index ? dynamicLayout.banks.second : dynamicLayout.banks.first) - 2 * inset)

            Repeater {
                model: dynamicLayout.rows.length + 1

                delegate: Row {
                    id: line

                    required property int index
                    readonly property var keys: dynamicLayout.keysFor(index, bank.trailing)
                    readonly property bool controls: index === dynamicLayout.rows.length
                    readonly property real stagger: index === 1 && !dynamicLayout.symbols && !dynamicLayout.address ? bank.width * 0.036 : 0
                    readonly property real keyWidth: width / keys.length

                    x: stagger
                    width: bank.width - 2 * stagger
                    height: dynamicLayout.rowHeight
                    layoutDirection: dynamicLayout.rtl ? Qt.RightToLeft : Qt.LeftToRight

                    Repeater {
                        model: line.keys

                        delegate: Key {
                            id: tile

                            required property var modelData
                            readonly property bool letter: typeof modelData !== "string"
                            readonly property bool space: text === " "
                            readonly property real controlWidth: Math.min(line.width / line.keys.length, line.width / (dynamicLayout.banks.split ? 5 : 10))

                            objectName: "input_" + bank.index + "_" + text
                            width: !line.controls ? line.keyWidth : space ? line.width - controlWidth * (line.keys.length - 1) : controlWidth
                            height: line.height
                            text: letter ? modelData.char : modelData
                            displayText: space ? qsTr("space") : letter && (dynamicLayout.shifted || dynamicLayout.capsLock) ? text.toUpperCase() : text
                            alternateChars: letter ? modelData.alts : []
                            keySurface: bank
                            iconName: {
                                switch (text) {
                                case "shift":
                                    return dynamicLayout.capsLock ? "caret-double-up" : "chevron-up";
                                case "backspace":
                                    return "delete";
                                case "emoji":
                                    return "smiley";
                                case "dismiss":
                                    return "chevron-down";
                                case "enter":
                                    return "corner-down-left";
                                default:
                                    return "";
                                }
                            }
                            highlighted: text === "shift" && (dynamicLayout.shifted || dynamicLayout.capsLock)
                            isSpecial: iconName !== "" || line.controls
                            autoRepeat: text === "backspace"
                            consumesHold: autoRepeat || text === "emoji"
                            onClicked: dynamicLayout.press(text, displayText)
                            onPressAndHold: if (text === "emoji")
                                dynamicLayout.languageSwitchClicked()
                            onAlternateSelected: character => dynamicLayout.keyClicked(character)
                        }
                    }
                }
            }
        }
    }

    Connections {
        function onLayoutLoaded(layout) {
            dynamicLayout.layoutData = JSON.parse(layout);
        }

        target: LanguageManager
    }
}
