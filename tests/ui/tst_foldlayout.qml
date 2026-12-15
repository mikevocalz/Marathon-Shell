import QtQuick
import QtTest
import "../../shell/qml/core/FoldLayout.js" as FoldLayout

TestCase {
    name: "FoldLayout"

    function feature() {
        return {
            windowWidth: 800,
            windowHeight: 600,
            orientation: "VERTICAL",
            state: "FLAT",
            isSeparating: true,
            occlusionType: "FULL",
            bounds: {
                left: 365,
                top: 0,
                right: 399,
                bottom: 600
            }
        };
    }

    function layout(f) {
        return FoldLayout.resolve(800, 600, JSON.stringify(f));
    }

    function test_book() {
        const split = layout(feature());
        compare(split.primary, Qt.rect(0, 0, 365, 600));
        compare(split.companion, Qt.rect(399, 0, 401, 600));
        verify(split.split);
    }

    function test_tabletop() {
        const f = feature();
        f.orientation = "HORIZONTAL";
        f.state = "HALF_OPENED";
        f.bounds = {
            left: 0,
            top: 290,
            right: 800,
            bottom: 310
        };
        compare(layout(f).primary, Qt.rect(0, 0, 800, 290));
        compare(layout(f).companion, Qt.rect(0, 310, 800, 290));
    }

    function test_crease() {
        const f = feature();
        f.state = "HALF_OPENED";
        f.occlusionType = "NONE";
        f.bounds.right = f.bounds.left;
        compare(layout(f).companion.x, 365);
        f.state = "FLAT";
        f.isSeparating = false;
        verify(!layout(f).split);
    }

    function test_invalidAndRotation() {
        const f = feature();
        verify(!FoldLayout.resolve(600, 800, JSON.stringify(f)).split);
        for (const raw of ["", "{", "null", "{}"])
            compare(FoldLayout.resolve(800, 600, raw).primary, Qt.rect(0, 0, 800, 600));
        for (const edge of [-1, 0, 365.1, 399, 400, "365", null]) {
            f.bounds.left = edge;
            verify(!layout(f).split);
        }
        f.bounds.left = 365;
        f.bounds.bottom = 599;
        verify(!layout(f).split);
    }

    function test_viewport() {
        const win = {
            width: 800,
            height: 600
        };
        compare(FoldLayout.viewport(win, null).width, 800);
        win.primaryPane = layout(feature()).primary;
        compare(FoldLayout.viewport(win, null).width, 365);
    }
}
