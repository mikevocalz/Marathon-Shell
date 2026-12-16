import QtQuick
import QtTest
import "../../../shell/qml/keyboard/Layouts" as Layouts
import "../../../shell/qml/core/FoldLayout.js" as FoldLayout

Item {
    width: 910
    height: 600

    Layouts.DynamicLayout {
        id: panel
        width: parent.width
        banks: FoldLayout.keyBanks(width, 1, 384, 421, false, true)
    }

    TestCase {
        name: "AdaptiveInput"
        when: windowShown

        SignalSpy {
            id: typed
            target: panel
            signalName: "keyClicked"
        }

        function makeRow(text) {
            const keys = [];
            for (const c of text)
                keys.push({
                    char: c,
                    alts: []
                });
            return {
                keys: keys
            };
        }

        function test_bothThumbs() {
            panel.layoutData = {
                rtl: false,
                rows: [makeRow("qwertyuiop"), makeRow("asdfghjkl"), makeRow("zxcvbnm")]
            };
            const left = findChild(panel, "input_0_g");
            const right = findChild(panel, "input_1_g");
            verify(left !== null && right !== null);
            tryVerify(() => left.mapToItem(panel, left.width, 0).x < 384 && right.mapToItem(panel, 0, 0).x >= 421);
            mouseClick(left);
            panel.shifted = true;
            mouseClick(right);
            compare(typed.count, 2);
            compare(typed.signalArguments[0][0], "g");
            compare(typed.signalArguments[1][0], "G");
            verify(findChild(panel, "input_0_ ") !== null);
            verify(findChild(panel, "input_1_ ") !== null);
        }
    }
}
