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

    function test_edgeOcclusion() {
        const f = feature();
        f.bounds.left = 1;
        f.bounds.right = 21;
        compare(layout(f).primary, Qt.rect(21, 0, 779, 600));
        compare(layout(f).companion.width, 0);
        f.bounds.left = 770;
        f.bounds.right = 798;
        compare(layout(f).primary, Qt.rect(0, 0, 770, 600));
    }

    function test_tabletsAndCover() {
        for (const size of [[320, 780], [768, 1024], [1280, 800], [1440, 960]]) {
            const w = size[0], h = size[1];
            const canvas = FoldLayout.resolve(w, h, "");
            compare(canvas.primary, Qt.rect(0, 0, w, h));
            verify(!canvas.split);
            for (const gap of [0, 1, 25, 62]) {
                const book = FoldLayout.simulate(w, h, "book", gap);
                const table = FoldLayout.simulate(w, h, "tabletop", gap);
                compare(book.companion.x - book.primary.width, gap);
                compare(table.companion.y - table.primary.height, gap);
                compare(book.companion.x + book.companion.width, w);
                compare(table.companion.y + table.companion.height, h);
            }
        }
    }

    function test_keyboardPosture() {
        verify(FoldLayout.rotateForTyping(true, true, 480, 640));
        verify(!FoldLayout.rotateForTyping(true, false, 480, 640));
        verify(!FoldLayout.rotateForTyping(true, true, 640, 480));
        verify(!FoldLayout.rotateForTyping(false, true, 390, 844));
        verify(!FoldLayout.keyBanks(360, 1, 0, 0, false, false).split);
        verify(!FoldLayout.keyBanks(720, 1, 0, 0, true, false).split);
        verify(!FoldLayout.keyBanks(1080, 2, 0, 0, false, false).split);
        for (const width of [768, 884, 1280, 1600]) {
            const banks = FoldLayout.keyBanks(width, 1, 0, 0, false, false);
            verify(banks.split && banks.optional);
            compare(banks.first, banks.second);
            verify(banks.first + banks.second < width);
            verify(!FoldLayout.keyBanks(width, 1, 0, 0, false, true).split);
        }
    }

    function test_innerKeyboardIndependentOfTabletWidth() {
        for (const width of [360, 412, 600, 634, 672]) {
            const cover = FoldLayout.simulate(width, 860, "single", 0);
            const flat = FoldLayout.simulate(width, 860, "flat", 0);
            verify(!flat.split && !cover.split);
            compare(flat.primary.width, width);
            verify(!FoldLayout.keyBanks(width, 1, 0, 0, false, false, cover.foldPoint).split);
            const banks = FoldLayout.keyBanks(width, 1, 0, 0, false, false, flat.foldPoint);
            verify(banks.split && banks.optional);
            verify(banks.first + banks.second < width);
            verify(!FoldLayout.keyBanks(width, 1, 0, 0, false, true, flat.foldPoint).split);
            verify(FoldLayout.keyBanks(width, 1, 0, 0, false, false, Qt.point(0, 430)).split);
        }
        const f = feature();
        f.isSeparating = false;
        f.occlusionType = "NONE";
        f.bounds.right = f.bounds.left;
        const flat = layout(f);
        compare(flat.foldPoint.x, 365);
        const banks = FoldLayout.keyBanks(800, 1, 0, 0, false, false, flat.foldPoint);
        verify(banks.first < 365 && 800 - banks.second > 365);
        verify(!FoldLayout.resolve(600, 800, JSON.stringify(f)).foldPoint);
        f.bounds.left = 2;
        f.bounds.right = 2;
        verify(!layout(f).foldPoint);
    }

    function test_keyboardAvoidsHinge() {
        for (const edges of [[365, 399], [360, 360], [480, 505], [290, 310]]) {
            const banks = FoldLayout.keyBanks(800, 1, edges[0], edges[1], false, true);
            verify(banks.split && !banks.optional);
            verify(banks.first < edges[0]);
            verify(800 - banks.second > edges[1]);
        }
    }

    function test_keyboardRows() {
        for (const row of ["qwertyuiop", "asdfghjkl", "zxcvbnm", "йцукенгшщзх", "ضصثقفغعهخحج"]) {
            const keys = row.split("");
            const first = FoldLayout.thumbRow(keys, true, false);
            const last = FoldLayout.thumbRow(keys, true, true);
            compare(first.length, last.length);
            compare(first.concat(last.slice(keys.length % 2)).join(""), row);
            compare(FoldLayout.thumbRow(keys, false, false).join(""), row);
        }
    }
}
