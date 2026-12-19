import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0

TestCase {
    id: testCase

    name: "SizeClass"
    when: windowShown
    visible: true
    width: 540
    height: 960

    Component {
        id: page

        Page {}
    }

    // Breakpoints are scaled units (2 * pixelRatio px), so one rule holds on
    // a 240-dpi keyboard phone and an unknown-dpi tablet alike.
    function test_classFollowsScaledUnits_data() {
        return [
            {
                tag: "599u",
                units: 599,
                cls: "compact"
            },
            {
                tag: "600u",
                units: 600,
                cls: "medium"
            },
            {
                tag: "839u",
                units: 839,
                cls: "medium"
            },
            {
                tag: "840u",
                units: 840,
                cls: "expanded"
            },
            {
                tag: "1199u",
                units: 1199,
                cls: "expanded"
            },
            {
                tag: "1200u",
                units: 1200,
                cls: "large"
            }
        ];
    }
    function test_classFollowsScaledUnits(data) {
        const p = createTemporaryObject(page, testCase, {
            width: data.units * 2 * Theme.pixelRatio
        });
        fuzzyCompare(p.widthUnits, data.units, 0.001);
        compare(p.sizeClass, data.cls);
        compare(p.mediumOrWider, data.cls !== "compact");
        compare(p.expandedOrWider, data.cls === "expanded" || data.cls === "large");
    }
}
