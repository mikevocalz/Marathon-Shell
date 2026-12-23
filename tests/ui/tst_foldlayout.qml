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

    // The Surface Duo: 1350 pixels, 84 of hinge, 1350 pixels.
    function test_screens() {
        const f = feature();
        f.windowWidth = 2784;
        f.windowHeight = 1800;
        f.bounds = {
            left: 1350,
            top: 0,
            right: 1434,
            bottom: 1800
        };
        const panel = Qt.size(1350, 1800);
        const both = (first, second, raw) => FoldLayout.resolveScreens(first, second, first, second, raw);
        const open = both(panel, panel, JSON.stringify(f));
        verify(open.split);
        compare(open.primary, Qt.rect(0, 0, 1350, 1800));
        compare(open.companion, Qt.rect(0, 0, 1350, 1800));

        // Turned with the phone: the panels' sample stays as it was.
        const turned = Qt.size(1800, 1350);
        const landscape = FoldLayout.resolveScreens(panel, panel, turned, turned, JSON.stringify(f));
        verify(landscape.split);
        compare(landscape.primary, Qt.rect(0, 0, 1800, 1350));
        compare(landscape.companion, Qt.rect(0, 0, 1800, 1350));

        const one = both(panel, panel, "");
        verify(!one.split);
        compare(one.primary, Qt.rect(0, 0, 1350, 1800));
        verify(!both(panel, Qt.size(1000, 1800), JSON.stringify(f)).split);
        verify(!both(turned, panel, JSON.stringify(f)).split);
        f.state = "CLOSED";
        verify(!both(panel, panel, JSON.stringify(f)).split);
        for (const raw of ["{", "null", "{}", "7"])
            verify(!both(panel, panel, raw).split);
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

    function test_simulator() {
        const book = FoldLayout.simulate(1500, 1440, "book", 60);
        compare(book.primary.width, 720);
        compare(book.companion.x, 780);
        const table = FoldLayout.simulate(1500, 1440, "tabletop", 60);
        compare(table.primary.height, 690);
        compare(table.companion.y, 750);
        const crease = FoldLayout.simulate(813, 844, "crease", 32);
        compare(crease.primary.width, crease.companion.x);
        compare(crease.companion.x + crease.companion.width, 813);
        verify(!FoldLayout.simulate(812, 844, "single", 32).split);
    }
}
