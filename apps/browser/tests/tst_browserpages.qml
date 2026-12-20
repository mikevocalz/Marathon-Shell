import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0

TestCase {
    id: testCase

    name: "BrowserPages"
    when: windowShown
    visible: true
    width: 540
    height: 1140

    Component {
        id: appComponent
        TestBrowser {}
    }
    Component {
        id: shareStubComponent
        QtObject {
            property int calls: 0
            function trigger() {
                calls++;
            }
        }
    }

    function makeApp(bookmarks, history) {
        const app = createTemporaryObject(appComponent, testCase);
        if (bookmarks)
            app.bookmarkStore.value = JSON.stringify(bookmarks);
        if (history)
            app.historyStore.value = JSON.stringify(history);
        tryCompare(app.pageStack, "depth", 1);
        tryVerify(() => app.webLayer !== null);
        waitForRendering(app.pageStack.currentPage);
        return app;
    }

    function settle(app, depth) {
        tryCompare(app.pageStack, "depth", depth);
        tryVerify(() => !app.pageStack.busy);
        waitForRendering(app.pageStack.currentPage);
        return app.pageStack.currentPage;
    }

    function push(app, name) {
        app.pageStack.push(Qt.resolvedUrl("../pages/" + name), {
            browser: app
        }, PageStackAction.Immediate);
        return settle(app, 2);
    }

    function test_toolbarButtonsFollowTheTab() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const back = findChild(page, "backButton");
        const forward = findChild(page, "forwardButton");
        verify(!back.enabled);
        verify(!forward.enabled);
        app.tabs.setProperty(0, "canGoBack", true);
        app.tabs.setProperty(0, "canGoForward", true);
        verify(back.enabled && forward.enabled);
        mouseClick(back);
        page.menuPanel.show(true);
        mouseClick(forward);
        compare(app.webLayer.backs, 1);
        compare(app.webLayer.forwards, 1);
    }

    function test_addressShowsTheHostAndBadge() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        app.tabs.setProperty(0, "isNewTab", false);
        app.navigateTo("https://www.kde.org/community");
        compare(findChild(page, "hostLabel").text, "kde.org");
        compare(findChild(page, "schemeIcon").source.toString(), "image://theme/icon-s-lock");
        app.navigateTo("http://plain.org");
        compare(findChild(page, "schemeIcon").source.toString(), "image://theme/icon-s-warning");
        compare(findChild(page, "addressButton").Accessible.name, "Address: plain.org");
    }

    function test_editingTheAddressSuggestsAndNavigates() {
        const app = makeApp([
            {
                url: "https://kde.org/",
                title: "KDE"
            }
        ]);
        const page = app.pageStack.currentPage;
        mouseClick(findChild(page, "addressButton"));
        verify(app.editingAddress);
        const field = findChild(page, "addressField");
        verify(field.visible);
        compare(field.text, app.currentTab.url);
        field.text = "kde";
        const list = findChild(page, "suggestionView");
        tryVerify(() => list.visible && list.count === 2);
        compare(list.model[1].kind, "bookmark");
        page.open(list.model[1].value);
        verify(!app.editingAddress);
        compare(app.currentTab.url, "https://kde.org/");
    }

    function test_rejectedAddressKeepsTheTypedText() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const before = app.currentTab.url;
        page.startEditing();
        const field = findChild(page, "addressField");
        field.text = "javascript:alert(1)";
        page.open(field.text);
        verify(app.editingAddress);
        compare(field.text, "javascript:alert(1)");
        compare(field.selectedText, "javascript:");
        compare(app.currentTab.url, before);
    }

    function test_focusedEmptyAddressOffersBookmarksAndRecent() {
        const app = makeApp([
            {
                url: "https://kde.org/",
                title: "KDE"
            }
        ], [
            {
                url: "https://qt.io/",
                title: "Qt",
                timestamp: 2
            }
        ]);
        const page = app.pageStack.currentPage;
        page.startEditing();
        const list = findChild(page, "suggestionView");
        tryVerify(() => list.visible && list.count === 2);
        compare(list.model.map(s => s.kind), ["bookmark", "history"]);
    }

    function test_enterInTheAddressNavigates() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        page.startEditing();
        const field = findChild(page, "addressField");
        field.text = "qt.io";
        tryVerify(() => field.activeFocus);
        keyClick(Qt.Key_Return);
        verify(!app.editingAddress);
        compare(app.currentTab.url, "https://qt.io");
    }

    function test_tappingTheDimmerCancelsEditing() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        page.startEditing();
        mouseClick(findChild(page, "addressDimmer"), 100, 100);
        verify(!app.editingAddress);
    }

    function test_scrollingHidesAndShowsTheToolbar() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        app.tabs.setProperty(0, "isLoading", false);
        verify(page.toolbarOpen);
        app.webLayer.scrolled(400);
        verify(!page.toolbarOpen);
        app.webLayer.scrolled(390);
        verify(!page.toolbarOpen);
        app.webLayer.scrolled(200);
        verify(page.toolbarOpen);
        app.webLayer.scrolled(600);
        verify(!page.toolbarOpen);
        app.tabs.setProperty(0, "isLoading", true);
        verify(page.toolbarOpen);
        app.tabs.setProperty(0, "isLoading", false);
        app.webLayer.scrolled(0);
        verify(page.toolbarOpen);
    }

    function test_toolbarFollowsSailfishBrowser() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const order = ["tabsButton", "backButton", "addressButton", "menuButton"].map(n => findChild(page, n).mapToItem(page, 0, 0).x);
        compare(order.slice().sort((a, b) => a - b), order);
        verify(findChild(page.menuPanel, "forwardButton") !== null);
    }

    function test_privateModeDisablesBookmarking() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        app.navigateTo("https://kde.org");
        verify(findChild(page, "bookmarkButton").enabled);
        app.setPrivateMode(true);
        app.navigateTo("https://kde.org");
        verify(!findChild(page, "bookmarkButton").enabled);
    }

    function test_tabsButtonOpensTheTabs() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const button = findChild(page, "tabsButton");
        compare(button.Accessible.name, "1 tab open. Show tabs");
        mouseClick(button);
        const tabs = settle(app, 2);
        compare(tabs.objectName, "tabsPage");
        compare(app.webLayer.captures, 1);
    }

    function test_fabricTabActions() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const surface = findChild(page, "tronMatches");
        app.webLayer.searchBridge = {
            mountSearch: item => item,
            updateSearch: (item, value) => true
        };
        const first = app.currentTab.tabId;
        const second = app.createNewTab("https://example.org/?q=secret", false);
        page.showTabs();
        tryCompare(surface, "panelActive", true);
        compare(app.pageStack.depth, 1);
        verify(!surface.panelJson.includes("secret"));
        verify(surface.panelRows[1].selected);
        surface.browserAction("panelPick:0", surface.revision);
        compare(app.currentTab.tabId, first);
        page.showTabs();
        const previous = surface.revision;
        const confirm = surface.panelRows.findIndex(row => row.action === "confirmAll");
        verify(confirm >= 0);
        surface.browserAction("panelPick:" + confirm, previous);
        compare(page.panelMode, "confirm");
        surface.browserAction("panelRemove:1", previous);
        compare(app.tabs.count, 2);
        surface.browserAction("panelPick:0", surface.revision);
        compare(page.panelMode, "tabs");
        surface.browserAction("panelRemove:1", surface.revision);
        compare(app.indexOfTab(second), -1);
        compare(app.currentTab.tabId, first);
        verify(!surface.panelActive);
        compare(app.closedUrl, "");
    }

    function test_fabricMenuOwnsOnlyOpenPanel() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const surface = findChild(page, "tronMatches");
        let snapshot = null;
        app.webLayer.searchBridge = {
            mountSearch: item => item,
            updateSearch: (item, value) => {
                snapshot = value;
                return true;
            }
        };
        mouseClick(findChild(page, "menuButton"));
        tryCompare(surface, "panelActive", true);
        verify(!page.menuPanel.expanded);
        verify(!findChild(page, "toolbar").enabled);
        verify(!app.webLayer.enabled);
        compare(surface.width, page.width);
        compare(surface.height, page.height);
        const old = snapshot.revision;
        surface.browserAction("panelClose", old);
        verify(!surface.visible);
        verify(findChild(page, "toolbar").enabled);
        verify(app.webLayer.enabled);
        mouseClick(findChild(page, "menuButton"));
        tryCompare(surface, "panelActive", true);
        const index = page.menuRows.findIndex(row => row.action === "newTab");
        verify(index >= 0);
        surface.browserAction("panelPick:" + index, old);
        compare(app.tabs.count, 1);
        const live = snapshot.revision;
        surface.browserAction("panelPick:" + index, live);
        surface.browserAction("panelPick:" + index, live);
        compare(app.tabs.count, 2);
        verify(!surface.panelActive);
    }

    function test_fabricMenuPinsPublicTabThroughTron() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const surface = findChild(page, "tronMatches");
        app.webLayer.searchBridge = {
            mountSearch: item => item,
            updateSearch: (item, value) => true
        };
        app.navigateTo("https://reading.example/article");
        page.toggleMenu();
        tryCompare(surface, "panelActive", true);
        let index = surface.panelRows.findIndex(row => row.action === "pin");
        verify(index >= 0);
        compare(surface.panelRows[index].label, "Pin tab");
        verify(!surface.panelRows[index].disabled);
        surface.browserAction("panelPick:" + index, surface.revision);
        verify(app.currentTab.isPinned);
        compare(JSON.parse(app.tabStore.value)[0].pinned, true);
        page.toggleMenu();
        index = surface.panelRows.findIndex(row => row.action === "pin");
        compare(surface.panelRows[index].label, "Unpin tab");
        surface.browserAction("panelPick:" + index, surface.revision);
        verify(!app.currentTab.isPinned);
        app.navigateTo("https://reading.example/callback?code=secret");
        page.toggleMenu();
        index = surface.panelRows.findIndex(row => row.action === "pin");
        verify(surface.panelRows[index].disabled);
    }

    function test_fabricMenuArchivesAndRestoresPublicTab() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const surface = findChild(page, "tronMatches");
        app.webLayer.searchBridge = {
            mountSearch: item => item,
            updateSearch: (item, value) => true
        };
        app.navigateTo("https://reading.example/article");
        app.tabs.setProperty(app.currentTabIndex, "title", "Reading");
        app.tabs.setProperty(app.currentTabIndex, "isLoading", false);
        app.tabs.setProperty(app.currentTabIndex, "isPlaying", false);
        app.tabs.setProperty(app.currentTabIndex, "isDownloading", false);
        app.tabs.setProperty(app.currentTabIndex, "hasUnsavedForm", false);
        page.toggleMenu();
        tryCompare(surface, "panelActive", true);
        const archive = surface.panelRows.findIndex(row => row.action === "archive");
        verify(archive >= 0);
        verify(!surface.panelRows[archive].disabled);
        surface.browserAction("panelPick:" + archive, surface.revision);
        compare(app.archivedTabs.length, 1);
        compare(app.closedUrl, "");
        page.showTabs();
        tryCompare(surface, "panelActive", true);
        const restore = surface.panelRows.findIndex(row => row.action === "restoreArchive:0");
        verify(restore >= 0);
        compare(surface.panelRows[restore].detail, "https://reading.example");
        surface.browserAction("panelPick:" + restore, surface.revision);
        compare(app.currentTab.url, "https://reading.example/article");
        compare(app.archivedTabs.length, 0);
    }

    function test_fabricLibraryPanelsKeepDataAndActionsInQt() {
        const history = [];
        const bookmarks = [];
        for (let i = 0; i < 31; ++i) {
            history.push({
                url: "https://history.example/" + i + "?q=" + i,
                title: "Visit " + i,
                timestamp: i
            });
            bookmarks.push({
                url: "https://bookmark.example/" + i,
                title: "Saved " + i,
                timestamp: i
            });
        }
        history[1] = {
            url: "https://private.example/reset-password?token=secret",
            title: "secret title",
            timestamp: 2
        };
        const app = makeApp(bookmarks, history);
        const page = app.pageStack.currentPage;
        const surface = findChild(page, "tronMatches");
        let snapshot = null;
        app.webLayer.searchBridge = {
            mountSearch: item => item,
            updateSearch: (item, value) => {
                snapshot = value;
                return true;
            }
        };
        page.showLibrary("history");
        tryCompare(surface, "panelActive", true);
        compare(app.pageStack.depth, 1);
        compare(page.panelMode, "history");
        verify(!snapshot.panelJson.includes("secret"));
        const old = snapshot.revision;
        const first = surface.panelRows.findIndex(row => row.action === "openHistory:0");
        verify(first >= 0);
        surface.browserAction("panelRemove:" + first, old);
        compare(app.history.length, 30);
        surface.browserAction("panelRemove:" + first, old);
        compare(app.history.length, 30);
        const next = surface.panelRows.findIndex(row => row.action.startsWith("libraryOffset:"));
        verify(next >= 0);
        surface.browserAction("panelPick:" + next, surface.revision);
        compare(page.libraryOffset, 27);
        const open = surface.panelRows.findIndex(row => row.action.startsWith("openHistory:"));
        const target = app.history[Number(surface.panelRows[open].action.slice(12))].url;
        surface.browserAction("panelPick:" + open, surface.revision);
        compare(app.currentTab.url, target);
        verify(!surface.panelActive);

        page.showLibrary("bookmarks");
        tryCompare(surface, "panelActive", true);
        const remove = surface.panelRows.findIndex(row => row.action === "openBookmark:0");
        surface.browserAction("panelRemove:" + remove, surface.revision);
        compare(app.bookmarks.length, 30);
        page.showLibrary("history");
        const clear = surface.panelRows.findIndex(row => row.action === "clearHistoryPrompt");
        surface.browserAction("panelPick:" + clear, surface.revision);
        compare(page.panelMode, "historyConfirm");
        surface.browserAction("panelPick:0", surface.revision);
        compare(page.panelMode, "history");
        const liveClear = surface.panelRows.findIndex(row => row.action === "clearHistoryPrompt");
        surface.browserAction("panelPick:" + liveClear, surface.revision);
        surface.browserAction("panelPick:1", surface.revision);
        compare(app.history.length, 0);
        verify(!surface.panelActive);
    }

    function test_fabricSettingsStayInTronAndKeepWritesInQt() {
        const app = makeApp([], [
            {
                url: "https://history.example/",
                title: "History",
                timestamp: 1
            }
        ]);
        const page = app.pageStack.currentPage;
        const surface = findChild(page, "tronMatches");
        app.webLayer.searchBridge = {
            mountSearch: item => item,
            updateSearch: (item, value) => true
        };
        page.toggleMenu();
        tryCompare(surface, "panelActive", true);
        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "settings"), surface.revision);
        compare(page.panelMode, "settings");
        compare(app.pageStack.depth, 1);

        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "settingsHome"), surface.revision);
        compare(page.panelMode, "settingsHome");
        compare(surface.panelRows[0].action, "settingsBack");
        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "setHome:3"), surface.revision);
        compare(app.homepageUrl, "about:blank");
        surface.browserAction("panelPick:0", surface.revision);
        compare(page.panelMode, "settings");

        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "settingsSearch"), surface.revision);
        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "setSearch:0"), surface.revision);
        compare(app.searchEngineName, "Google");
        surface.browserAction("panelPick:0", surface.revision);
        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "settingsClear"), surface.revision);
        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "clearAllSettings"), surface.revision);
        compare(page.panelMode, "settingsClearAllConfirm");
        compare(app.history.length, 1);
        compare(app.webLayer.clears, 0);
        compare(surface.panelRows[1].detail, "This cannot be undone");
        surface.browserAction("panelPick:0", surface.revision);
        compare(page.panelMode, "settingsClear");
        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "clearAllSettings"), surface.revision);
        surface.browserAction("panelPick:" + surface.panelRows.findIndex(row => row.action === "confirmClearAllSettings"), surface.revision);
        compare(app.history.length, 0);
        compare(app.webLayer.clears, 1);
        compare(page.panelMode, "settings");
        compare(app.pageStack.depth, 1);
    }

    function test_linkActionsOnlyAppearForPublicSafePages() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        const share = createTemporaryObject(shareStubComponent, page);
        page.shareAvailable = true;
        page.shareAction = share;
        app.navigateTo("https://example.org/article?page=2");
        verify(page.menuRows.some(row => row.action === "copyLink"));
        verify(page.menuRows.some(row => row.action === "shareLink"));
        compare(page.shareResources.length, 1);
        compare(page.shareResources[0].data, "https://example.org/article?page=2");
        page.invokeMenuAction("shareLink");
        compare(share.calls, 1);
        app.navigateTo("https://example.org/callback?code=secret");
        verify(!page.menuRows.some(row => row.action === "copyLink"));
        verify(!page.menuRows.some(row => row.action === "shareLink"));
        compare(page.shareResources.length, 0);
        verify(!page.shareCurrentLink());
        compare(share.calls, 1);
        app.setPrivateMode(true);
        verify(!page.menuRows.some(row => row.action === "copyLink"));
        verify(!page.menuRows.some(row => row.action === "shareLink"));
        compare(page.shareResources.length, 0);
    }

    function test_menuPanelActions() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        app.navigateTo("https://kde.org");
        mouseClick(findChild(page, "menuButton"));
        const panel = page.menuPanel;
        tryVerify(() => panel.open && !panel.moving);
        mouseClick(findChild(panel, "bookmarkButton"));
        compare(app.bookmarks[0].url, "https://kde.org");
        mouseClick(findChild(panel, "reloadButton"));
        compare(app.webLayer.reloads, 1);
        tryVerify(() => !panel.open && !panel.moving);
        page.menuPanel.show(true);
        mouseClick(findChild(panel, "historyRow"));
        compare(settle(app, 2).objectName, "historyPage");
    }

    function test_menuPanelNewTabAndPrivate() {
        const app = makeApp();
        const page = app.pageStack.currentPage;
        page.menuPanel.show(true);
        mouseClick(findChild(page.menuPanel, "newTabRow"));
        compare(app.tabs.count, 2);
        verify(app.editingAddress);
        page.stopEditing();
        page.menuPanel.show(true);
        mouseClick(findChild(page.menuPanel, "privateRow"));
        verify(app.isPrivateMode);
        compare(app.tabs.count, 1);
        compare(findChild(page, "schemeIcon").source.toString(), "image://theme/icon-s-privacy");
    }

    function test_tabsPage() {
        const app = makeApp();
        app.createNewTab("https://b.org", false);
        app.tabs.setProperty(1, "title", "Bee");
        const page = push(app, "TabsPage.qml");
        const grid = findChild(page, "tabsView");
        compare(grid.count, 2);
        const second = grid.itemAtIndex(1);
        compare(second.Accessible.name, "Bee, current tab");
        mouseClick(grid.itemAtIndex(0));
        settle(app, 1);
        compare(app.currentTabIndex, 0);
    }

    function test_privateTabsRedactNamesAndImages() {
        const app = makeApp();
        app.setPrivateMode(true);
        app.tabs.setProperty(0, "title", "Secret");
        app.tabs.setProperty(0, "thumbnail", "image://theme/icon-l-browser");
        const page = push(app, "TabsPage.qml");
        const card = findChild(page, "tabsView").itemAtIndex(0);
        compare(card.Accessible.name, "Private tab 1, current tab");
        compare(findChild(card, "closeTabButton").Accessible.name, "Close tab: Private tab 1");
        compare(findChild(card, "thumbnail").source.toString(), "");
    }

    function test_tabsPageClosesTabs() {
        const app = makeApp();
        app.createNewTab("https://b.org", false);
        const page = push(app, "TabsPage.qml");
        const grid = findChild(page, "tabsView");
        mouseClick(findChild(grid.itemAtIndex(1), "closeTabButton"));
        compare(app.tabs.count, 1);
        tryCompare(grid, "count", 1);
    }

    function test_tabsPageNewTab() {
        const app = makeApp();
        const page = push(app, "TabsPage.qml");
        page.newTab();
        settle(app, 1);
        compare(app.tabs.count, 2);
        verify(app.editingAddress);
    }

    function test_bookmarksPage() {
        const app = makeApp([
            {
                url: "https://kde.org",
                title: "KDE"
            },
            {
                url: "https://qt.io",
                title: "Qt"
            }
        ]);
        const page = push(app, "BookmarksPage.qml");
        const view = findChild(page, "bookmarksView");
        compare(view.count, 2);
        page.searchText = "qt";
        compare(view.count, 1);
        page.open("https://qt.io");
        settle(app, 1);
        compare(app.currentTab.url, "https://qt.io");
    }

    function test_longBookmarkKeepsItsFullIdentityAndKeyboardTarget() {
        const title = "<b>A very long saved page title with many words</b>";
        const target = "https://example.test/first/source";
        const app = makeApp([
            {
                url: target,
                title: title
            },
            {
                url: "https://example.test/second/source",
                title: title
            }
        ]);
        app.width = 320;
        const page = push(app, "BookmarksPage.qml");
        const view = findChild(page, "bookmarksView");
        tryVerify(() => view.itemAtIndex(0) !== null);
        const row = view.itemAtIndex(0);
        const label = findChild(row, "summaryText");
        row.font.pixelSize = Theme.fontSizeLarge;
        tryVerify(() => label.lineCount > 1);
        compare(label.text, title);
        compare(label.textFormat, Text.PlainText);
        verify(!label.truncated);
        verify(row.Accessible.name.indexOf(target) >= 0);
        row.forceActiveFocus();
        keyClick(Qt.Key_Return);
        settle(app, 1);
        compare(app.currentTab.url, target);
    }

    function test_bookmarksPlaceholder() {
        const app = makeApp();
        const page = push(app, "BookmarksPage.qml");
        verify(findChild(page, "placeholder").enabled);
        compare(findChild(page, "placeholder").text, "No bookmarks yet");
    }

    function test_bookmarksInPrivateModeHideThePulley() {
        const app = makeApp();
        app.setPrivateMode(true);
        app.navigateTo("https://kde.org");
        const page = push(app, "BookmarksPage.qml");
        verify(!findChild(page, "pulley").visible);
        compare(findChild(page, "placeholder").hintText, "Bookmarks are off in private browsing");
        app.setPrivateMode(false);
        app.navigateTo("https://kde.org");
        verify(findChild(page, "pulley").visible);
    }

    function test_bookmarkDeleteUsesRemorse() {
        const app = makeApp([
            {
                url: "https://kde.org",
                title: "KDE"
            }
        ]);
        const page = push(app, "BookmarksPage.qml");
        const view = findChild(page, "bookmarksView");
        const item = view.itemAtIndex(0);
        const remorse = item.remorseDelete(function () {
            app.removeBookmark("https://kde.org");
        });
        compare(app.bookmarks.length, 1);
        remorse.trigger();
        tryCompare(app.bookmarks, "length", 0);
    }

    function test_historyPage() {
        const now = Date.now();
        const app = makeApp(null, [
            {
                url: "https://a.org",
                title: "A",
                timestamp: now,
                visitCount: 3
            },
            {
                url: "https://b.org",
                title: "B",
                timestamp: now - 3 * 86400000,
                visitCount: 1
            }
        ]);
        const page = push(app, "HistoryPage.qml");
        const view = findChild(page, "historyView");
        compare(view.count, 2);
        compare(view.model.get(0).group, "Today");
        compare(view.model.get(1).group, "This week");
        page.searchText = "b.org";
        compare(view.count, 1);
        app.removeHistory("https://b.org");
        compare(view.count, 0);
        verify(findChild(page, "placeholder").enabled);
        compare(findChild(page, "placeholder").text, "No matching pages");
    }

    function test_historyEmptyInPrivateMode() {
        const app = makeApp();
        app.setPrivateMode(true);
        const page = push(app, "HistoryPage.qml");
        compare(findChild(page, "placeholder").hintText, "Private browsing doesn't keep history");
    }

    function test_settingsPage() {
        const app = makeApp();
        const page = push(app, "SettingsPage.qml");
        mouseClick(findChild(page, "privateSwitch"));
        verify(app.isPrivateMode);
        verify(findChild(page, "privateSwitch").checked);
        const engines = findChild(page, "searchEngineBox");
        compare(engines.value, "DuckDuckGo");
        const homepage = findChild(page, "homepageBox");
        compare(homepage.value, "DuckDuckGo");
        verify(!page.homepageField.visible);
    }

    function test_settingsCustomHomepage() {
        const app = makeApp();
        app.setHomepage("https://mine.org");
        const page = push(app, "SettingsPage.qml");
        compare(findChild(page, "homepageBox").value, "Custom");
        verify(page.homepageField.visible);
        page.homepageField.text = "other.org";
        page.commitHomepage();
        compare(app.homepageUrl, "https://other.org");
    }

    function test_settingsRejectsANonAddressHomepage() {
        const app = makeApp();
        app.setHomepage("https://mine.org");
        const page = push(app, "SettingsPage.qml");
        page.homepageField.text = "foo bar";
        verify(!page.commitHomepage());
        verify(page.homepageField.errorHighlight);
        compare(page.homepageField.text, "foo bar");
        compare(app.homepageUrl, "https://mine.org");
        page.homepageField.text = "foo.org";
        verify(!page.homepageField.errorHighlight);
    }

    function test_settingsClearBrowsingData() {
        const app = makeApp(null, [
            {
                url: "https://a.org",
                title: "A",
                timestamp: 1
            }
        ]);
        const page = push(app, "SettingsPage.qml");
        mouseClick(findChild(page, "clearDataItem"));
        const dialog = settle(app, 3);
        compare(dialog.objectName, "clearDataDialog");
        findChild(dialog, "cookiesSwitch").checked = false;
        dialog.accept();
        settle(app, 2);
        compare(app.history.length, 1);
        const remorse = findChild(page, "remorse");
        remorse.trigger();
        tryCompare(app.history, "length", 0);
        compare(app.webLayer.clears, 0);
    }

    function test_clearDataDialogNeedsAChoice() {
        const app = makeApp();
        const page = push(app, "SettingsPage.qml");
        page.clearBrowsingData();
        const dialog = settle(app, 3);
        verify(dialog.canAccept);
        findChild(dialog, "historySwitch").checked = false;
        findChild(dialog, "cookiesSwitch").checked = false;
        verify(!dialog.canAccept);
    }

    function test_settingsSelectEngine() {
        const app = makeApp();
        const page = push(app, "SettingsPage.qml");
        const engines = findChild(page, "searchEngineBox");
        engines.forceActiveFocus();
        keyClick(Qt.Key_Return);
        tryVerify(() => engines._controller.menuOpen);
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Return);
        tryCompare(app, "searchEngineName", "Bing");
        compare(app.searchEngineUrl, "https://www.bing.com/search?q=");
    }
}
