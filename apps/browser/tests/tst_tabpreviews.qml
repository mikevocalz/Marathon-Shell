import QtQuick
import QtTest
import "../components"
import "../BrowserLogic.js" as Logic

TestCase {
    id: owner
    name: "TabPreviews"

    property bool isPrivateMode: false
    property alias tabs: rows
    readonly property var currentTab: rows.count ? rows.get(0) : null
    ListModel {
        id: rows
    }
    TabPreviews {
        id: previews
        browser: owner
    }

    function indexOfTab(id) {
        return currentTab && currentTab.tabId === id ? 0 : -1;
    }

    function init() {
        previews.reset();
        rows.clear();
        isPrivateMode = false;
        rows.append(Logic.tabRow(1, "https://news.test/post", "Story", false));
    }

    function test_onlyNewestRequestCanPublish() {
        compare(previews.origin, "https://news.test");
        compare(previews.title, "Story");
        const stale = previews.begin(1);
        const latest = previews.begin(1);
        latest({
            url: "image://fixture/new"
        });
        stale({
            url: "image://fixture/old"
        });
        compare(previews.thumbnail, "image://fixture/new");
        previews.discard(1);
        compare(previews.thumbnail, "");
        verify(!previews.images[1]);
    }

    function test_profileReplacement() {
        const pending = previews.begin(1);
        previews.reset();
        isPrivateMode = true;
        compare(previews.title, "");
        compare(previews.origin, "");
        compare(previews.begin(1), null);
        isPrivateMode = false;
        pending({
            url: "image://fixture/old"
        });
        compare(currentTab.thumbnail, "");
    }

    function test_navigationAndClose() {
        const first = previews.begin(1);
        rows.setProperty(0, "url", "https://news.test/next");
        first({
            url: "image://fixture/old"
        });
        compare(currentTab.thumbnail, "");
        const second = previews.begin(1);
        rows.clear();
        second({
            url: "image://fixture/closed"
        });
        verify(!previews.images[1]);
    }

    function test_blockedStates() {
        for (const role of ["isLoading", "isCrashed", "loadError"]) {
            rows.setProperty(0, role, role === "loadError" ? "Offline" : true);
            compare(previews.begin(1), null);
            compare(previews.title, "");
            rows.setProperty(0, role, role === "loadError" ? "" : false);
        }
        rows.setProperty(0, "url", "https://news.test/search?q=personal");
        compare(previews.begin(1), null);
        compare(previews.title, "");
        rows.setProperty(0, "url", "https://example.test/callback/private");
        compare(previews.begin(1), null);
        compare(previews.origin, "");
        compare(previews.title, "");
    }
}
