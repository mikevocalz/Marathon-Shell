pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Sailfish.Share 1.0
import Marathon.Silica 1.0
import "../BrowserLogic.js" as Logic
import "../components"

Page {
    id: root

    property var browser

    readonly property var tab: browser.currentTab
    readonly property bool localStart: !!webLoader.item?.searchBridge && tab?.url === "about:blank" && !tab.isLoading && !tab.loadError && !tab.isCrashed && width >= 360 && height >= 560
    readonly property bool loading: tab !== null && tab.isLoading === true
    readonly property bool bookmarked: tab !== null && Logic.isBookmarked(browser.bookmarks, tab.url)
    readonly property var shareResources: browser.canCopyCurrentLink && tab ? [
        {
            name: tab.title || Logic.displayHost(tab.url) || qsTr("Link"),
            data: String(tab.url)
        }
    ] : []
    property bool shareAvailable: KeelShareService.available()
    property var shareAction: systemShare
    property bool toolbarShown: true
    // Snapshot ListModel eligibility when the menu opens. Reading tab roles from
    // the menuRows binding forms a Qt dependency loop during renderer updates.
    property bool archiveAvailable: false
    property real _lastScrollY: 0
    readonly property bool toolbarOpen: toolbarShown || loading || !!tab?.loadError || !!tab?.isCrashed || browser.editingAddress || menuPanel.open || matches.panelOpen
    readonly property alias addressField: addressField
    readonly property alias menuPanel: menuPanel
    readonly property var menuRows: [
        {
            action: "newTab",
            label: qsTr("New tab"),
            disabled: browser.tabs.count >= browser.maxTabs,
            detail: browser.tabs.count >= browser.maxTabs ? qsTr("Tab limit reached") : ""
        },
        {
            action: "private",
            label: browser.isPrivateMode ? qsTr("Leave private browsing") : qsTr("Private browsing")
        },
        {
            action: "bookmarks",
            label: qsTr("Bookmarks")
        },
        {
            action: "history",
            label: qsTr("History")
        },
        {
            action: "settings",
            label: qsTr("Settings")
        },
        {
            action: "forward",
            label: qsTr("Forward"),
            disabled: tab === null || tab.canGoForward !== true
        },
        {
            action: "bookmark",
            label: bookmarked ? qsTr("Remove bookmark") : qsTr("Bookmark this page"),
            disabled: browser.isPrivateMode || tab === null || Logic.schemeBadge(tab.url) === "none"
        },
        {
            action: "pin",
            label: tab !== null && tab.isPinned === true ? qsTr("Unpin tab") : qsTr("Pin tab"),
            disabled: browser.isPrivateMode || tab === null || !Logic.canPreview(tab.url)
        },
        {
            action: "archive",
            label: qsTr("Archive tab"),
            disabled: !root.archiveAvailable
        },
        {
            action: "copyLink",
            label: qsTr("Copy link")
        },
        {
            action: "shareLink",
            label: qsTr("Share link")
        },
        {
            action: "reload",
            label: loading ? qsTr("Stop loading") : qsTr("Reload")
        }
    ].filter(row => row.action !== "copyLink" || browser.canCopyCurrentLink).filter(row => row.action !== "shareLink" || browser.canCopyCurrentLink && root.shareAvailable)

    function shareCurrentLink() {
        if (!browser.canCopyCurrentLink || !shareAvailable || !shareAction)
            return false;
        shareAction.trigger();
        return true;
    }

    function startEditing() {
        browser.editingAddress = true;
        addressField.text = tab && tab.url !== "about:blank" ? tab.url : "";
        addressField.forceActiveFocus();
        addressField.selectAll();
    }

    function stopEditing() {
        browser.editingAddress = false;
        addressField.focus = false;
    }

    // A rejected address stays in the field with its scheme selected.
    function open(text) {
        const target = Logic.resolveInput(text, browser.searchEngineUrl);
        if (target.error) {
            Notices.show(target.error);
            addressField.forceActiveFocus();
            addressField.select(addressField.text.search(/\S/), addressField.text.indexOf(":") + 1);
            return;
        }
        stopEditing();
        browser.navigateTo(text);
    }

    property string panelMode: "menu"
    property int tabOffset: 0
    property int libraryOffset: 0

    function toggleMenu() {
        if (matches.bridge) {
            panelMode = "menu";
            if (!matches.panelOpen)
                archiveAvailable = browser.canArchiveCurrentTab();
            matches.panelOpen = !matches.panelOpen;
        } else if (menuPanel.open)
            menuPanel.hide();
        else
            menuPanel.show();
    }

    function closeOverlays() {
        if (matches.panelOpen) {
            matches.panelOpen = false;
            return true;
        }
        if (menuPanel.open) {
            menuPanel.hide();
            return true;
        }
        if (matches.reviewing) {
            matches.browserAction("cancelMatch", matches.revision);
            return true;
        }
        if (browser.editingAddress) {
            stopEditing();
            return true;
        }
        return false;
    }

    function showPage(name) {
        menuPanel.hide();
        pageStack.push(Qt.resolvedUrl(name), {
            browser: browser
        });
    }

    function showTabs() {
        if (matches.bridge) {
            tabOffset = Math.max(0, Math.floor(browser.currentTabIndex / 26) * 26);
            panelMode = "tabs";
            matches.panelOpen = true;
            return;
        }
        if (browser.webLayer && !browser.isPrivateMode)
            browser.webLayer.capture();
        pageStack.push(Qt.resolvedUrl("TabsPage.qml"), {
            browser: browser
        });
    }

    function showLibrary(mode) {
        if (!matches.bridge) {
            showPage(mode === "bookmarks" ? "BookmarksPage.qml" : "HistoryPage.qml");
            return;
        }
        libraryOffset = 0;
        panelMode = mode;
        matches.panelOpen = true;
    }

    function removePanelRow(rowIndex) {
        if (rowIndex < 0 || rowIndex >= matches.panelRows.length)
            return;
        const action = matches.panelRows[rowIndex].action;
        if (action.startsWith("switch:")) {
            matches.panelOpen = false;
            browser.closeTab(Number(action.slice(7)));
        } else if (action.startsWith("openBookmark:") || action.startsWith("unavailableBookmark:")) {
            const index = Number(action.slice(action.startsWith("openBookmark:") ? 13 : 20));
            if (index >= 0 && index < browser.bookmarks.length)
                browser.removeBookmark(browser.bookmarks[index].url);
        } else if (action.startsWith("openHistory:") || action.startsWith("unavailableHistory:")) {
            const index = Number(action.slice(action.startsWith("openHistory:") ? 12 : 19));
            if (index >= 0 && index < browser.history.length)
                browser.removeHistory(browser.history[index].url);
        }
    }

    function invokeMenuAction(action) {
        if (action === "confirmAll" || action === "cancelAll") {
            panelMode = action === "confirmAll" ? "confirm" : "tabs";
            return;
        }
        if (action === "clearHistoryPrompt" || action === "cancelClearHistory") {
            panelMode = action === "clearHistoryPrompt" ? "historyConfirm" : "history";
            return;
        }
        if (action.startsWith("offset:")) {
            tabOffset = Number(action.slice(7));
            return;
        }
        if (action.startsWith("libraryOffset:")) {
            libraryOffset = Number(action.slice(14));
            return;
        }
        if (matches.bridge && (action === "settings" || action === "settingsHome" || action === "settingsSearch" || action === "settingsClear")) {
            panelMode = action;
            return;
        }
        if (action === "settingsBack") {
            panelMode = "settings";
            return;
        }
        if (action === "settingsPrivate") {
            browser.setPrivateMode(!browser.isPrivateMode);
            panelMode = "settings";
            return;
        }
        if (action.startsWith("setHome:")) {
            const index = Number(action.slice(8));
            if (index >= 0 && index < Logic.homepages.length)
                browser.setHomepage(Logic.homepages[index].url);
            panelMode = "settingsHome";
            return;
        }
        if (action === "setHomeCurrent") {
            const current = browser.currentTab && Logic.canPreview(browser.currentTab.url) ? String(browser.currentTab.url).match(/^https?:\/\/[^/?#]+/i)[0] : "";
            if (current)
                browser.setHomepage(current);
            panelMode = "settingsHome";
            return;
        }
        if (action.startsWith("setSearch:")) {
            const index = Number(action.slice(10));
            if (index >= 0 && index < Logic.searchEngines.length)
                browser.setSearchEngine(Logic.searchEngines[index].name, Logic.searchEngines[index].url);
            panelMode = "settingsSearch";
            return;
        }
        if (action === "clearHistorySettings" || action === "clearSitesSettings" || action === "clearAllSettings") {
            panelMode = action === "clearHistorySettings" ? "settingsClearHistoryConfirm" : action === "clearSitesSettings" ? "settingsClearSitesConfirm" : "settingsClearAllConfirm";
            return;
        }
        if (action === "settingsClearCancel") {
            panelMode = "settingsClear";
            return;
        }
        if (action === "confirmClearHistorySettings" || action === "confirmClearSitesSettings" || action === "confirmClearAllSettings") {
            if (action !== "confirmClearSitesSettings")
                browser.clearHistory();
            if (action !== "confirmClearHistorySettings")
                browser.clearSiteData();
            panelMode = "settings";
            return;
        }
        if (action.startsWith("openBookmark:") || action.startsWith("openHistory:")) {
            const bookmark = action.startsWith("openBookmark:");
            const index = Number(action.slice(bookmark ? 13 : 12));
            const source = bookmark ? browser.bookmarks : browser.history;
            if (index >= 0 && index < source.length) {
                matches.panelOpen = false;
                browser.navigateTo(source[index].url);
            }
            return;
        }
        if (action.startsWith("unavailableBookmark:") || action.startsWith("unavailableHistory:"))
            return;
        matches.panelOpen = false;
        if (action.startsWith("switch:")) {
            browser.switchToTab(Number(action.slice(7)));
            return;
        }
        if (action.startsWith("reopen:")) {
            browser.reopenClosed(Number(action.slice(7)));
            return;
        }
        if (action.startsWith("restoreArchive:")) {
            browser.restoreArchived(Number(action.slice(15)));
            return;
        }
        switch (action) {
        case "closeAll":
            browser.closeAllTabs();
            break;
        case "clearHistory":
            browser.clearHistory();
            break;
        case "newTab":
            browser.createNewTab();
            break;
        case "private":
            browser.setPrivateMode(!browser.isPrivateMode);
            break;
        case "bookmarks":
            showLibrary("bookmarks");
            break;
        case "history":
            showLibrary("history");
            break;
        case "settings":
            showPage("SettingsPage.qml");
            break;
        case "forward":
            browser.goForward();
            break;
        case "bookmark":
            browser.toggleBookmark();
            break;
        case "pin":
            browser.toggleCurrentTabPinned();
            break;
        case "archive":
            browser.archiveCurrentTab();
            break;
        case "copyLink":
            browser.copyCurrentLink();
            break;
        case "shareLink":
            shareCurrentLink();
            break;
        case "reload":
            browser.reloadOrStop();
            break;
        }
    }

    function followScroll(y) {
        if (y <= 0) {
            toolbarShown = true;
        } else if (Math.abs(y - _lastScrollY) < Theme.paddingLarge) {
            return;
        } else {
            toolbarShown = y < _lastScrollY;
        }
        _lastScrollY = y;
    }

    objectName: "mainPage"
    backNavigation: false
    showNavigationIndicator: false

    Connections {
        target: root.browser
        function onAddressRequested() {
            root.startEditing();
        }
        function onCurrentTabIndexChanged() {
            root.toolbarShown = true;
            root._lastScrollY = 0;
        }
    }

    Loader {
        id: webLoader
        enabled: !root.localStart && !matches.panelOpen
        visible: !root.localStart

        anchors {
            fill: parent
            bottomMargin: root.toolbarOpen ? toolbar.height : 0
        }
        Component.onCompleted: setSource(root.browser.webLayerSource, {
            browser: root.browser
        })
        onLoaded: root.browser.webLayer = item
    }

    Connections {
        target: webLoader.item
        function onScrolled(y) {
            root.followScroll(y);
        }
    }

    ShareAction {
        id: systemShare

        mimeType: "text/x-url"
        title: qsTr("Share link")
        resources: root.shareResources
    }

    Loader {
        anchors.fill: parent
        active: root.localStart
        sourceComponent: StartBackdrop {
            dark: matches.appearance.colorScheme === Qt.ColorScheme.Dark
            privateMode: root.browser.isPrivateMode
        }
    }

    MouseArea {
        objectName: "addressDimmer"
        anchors.fill: parent
        visible: root.browser.editingAddress
        onClicked: root.stopEditing()

        Rectangle {
            anchors.fill: parent
            color: Theme.rgba(Theme.overlayBackgroundColor, Theme.opacityOverlay)
        }
    }

    BrowserShortcuts {
        browser: root.browser
        active: matches.allowRecovery
        composing: !!matches.input.inputMethodComposing
        onEditAddress: {
            if (root.browser.editingAddress)
                addressField.selectAll();
            else
                root.startEditing();
        }
        onDismiss: root.closeOverlays()
    }

    TronMatches {
        id: matches

        objectName: "tronMatches"
        anchors.horizontalCenter: parent.horizontalCenter
        readonly property bool startSize: root.localStart && !root.browser.editingAddress
        anchors.bottom: panelActive ? parent.bottom : startSize ? parent.bottom : toolbar.top
        anchors.bottomMargin: panelActive ? 0 : startSize ? Math.max(20, Math.round(root.height * 0.054)) : 0
        z: panelActive ? 1000 : 0
        allowStart: startSize && allowRecovery
        onStartAction: action => {
            switch (action) {
            case "address":
                root.startEditing();
                break;
            case "history":
                root.showLibrary("history");
                break;
            case "bookmarks":
                root.showLibrary("bookmarks");
                break;
            case "newTab":
                root.browser.createNewTab();
                break;
            case "tabs":
                root.showTabs();
                break;
            case "more":
                root.toggleMenu();
                break;
            case "google":
            case "youtube":
            case "mobbin":
            case "figma":
                root.open("https://www." + action + ".com/");
                break;
            }
        }
        width: panelActive ? parent.width : startSize ? Math.min(620, root.width - 40) : Math.min(Math.max(Math.min(220, parent.width), parent.width - 2 * Theme.horizontalPageMargin), root.browser.editingAddress ? 640 : 320)
        height: panelActive ? parent.height : startSize ? 260 : Math.min(64, toolbar.y)
        browser: root.browser
        editor: addressField
        bridge: webLoader.item?.searchBridge ?? null
        panelTitle: root.panelMode === "tabs" ? qsTr("Tabs") : root.panelMode === "confirm" ? qsTr("Close all tabs?") : root.panelMode === "bookmarks" ? qsTr("Bookmarks") : root.panelMode === "history" ? qsTr("History") : root.panelMode === "historyConfirm" ? qsTr("Clear browsing history?") : root.panelMode === "settings" ? qsTr("Settings") : root.panelMode === "settingsHome" ? qsTr("Home page") : root.panelMode === "settingsSearch" ? qsTr("Search on") : root.panelMode === "settingsClear" ? qsTr("Clear browsing data") : root.panelMode === "settingsClearHistoryConfirm" ? qsTr("Clear browsing history?") : root.panelMode === "settingsClearSitesConfirm" ? qsTr("Clear cookies and cache?") : root.panelMode === "settingsClearAllConfirm" ? qsTr("Clear all browsing data?") : qsTr("Menu")
        panelRows: !panelOpen ? [] : root.panelMode.startsWith("settings") ? Logic.settingsPanelRows(root.browser, root.panelMode) : root.panelMode === "tabs" ? Logic.tabPanelRows(root.browser, root.tabOffset) : root.panelMode === "bookmarks" || root.panelMode === "history" ? Logic.libraryPanelRows(root.browser, root.panelMode, root.libraryOffset) : root.panelMode === "confirm" ? [
            {
                action: "cancelAll",
                label: qsTr("Cancel")
            },
            {
                action: "closeAll",
                label: qsTr("Close all tabs")
            }
        ] : root.panelMode === "historyConfirm" ? [
            {
                action: "cancelClearHistory",
                label: qsTr("Cancel")
            },
            {
                action: "clearHistory",
                label: qsTr("Clear browsing history")
            }
        ] : root.menuRows
        onPanelRemove: rowIndex => root.removePanelRow(rowIndex)
        allowRecovery: root.visible && root.browser.applicationActive && pageStack.currentPage === root && !menuPanel.expanded && !panelOpen
        onPanelAction: action => root.invokeMenuAction(action)
        onPanelDismissed: panelOpen = false
        Shortcut {
            sequence: "Escape"
            enabled: matches.panelActive
            autoRepeat: false
            onActivated: matches.panelOpen = false
        }
        onRecover: tabId => webLoader.item.recover(tabId)
        onAccepted: root.stopEditing()
        onSubmitted: text => root.open(text)
    }

    Binding {
        target: webLoader.item
        property: "recoveryHeight"
        when: !!webLoader.item?.searchBridge
        value: matches.recovering ? matches.height : 0
    }

    SilicaListView {
        id: suggestionView

        objectName: "suggestionView"
        anchors {
            left: parent.left
            right: parent.right
            bottom: toolbar.top
        }
        height: Math.min(contentHeight, toolbar.y)
        visible: root.browser.editingAddress && count > 0
        verticalLayoutDirection: ListView.BottomToTop
        clip: true
        model: root.browser.editingAddress && !matches.bridge ? Logic.addressRows(root.browser, addressField.text === (root.tab ? root.tab.url : "") ? "" : addressField.text) : []

        delegate: ListItem {
            id: suggestion

            required property var modelData

            contentHeight: Theme.itemSizeMedium
            readonly property string actionTitle: modelData.kind === "tab" ? qsTr("Switch to %1").arg(modelData.title) : modelData.kind === "archive" ? qsTr("Restore %1").arg(modelData.title) : modelData.title
            Accessible.name: actionTitle
            onClicked: {
                if (modelData.kind === "tab" || modelData.kind === "archive") {
                    if (Logic.selectLocalRow(root.browser, modelData))
                        root.stopEditing();
                } else {
                    root.open(modelData.value);
                }
            }

            Icon {
                id: kindIcon

                x: Theme.horizontalPageMargin
                anchors.verticalCenter: parent.verticalCenter
                source: {
                    switch (suggestion.modelData.kind) {
                    case "bookmark":
                        return "image://theme/icon-m-favorite";
                    case "history":
                        return "image://theme/icon-m-history";
                    case "go":
                        return "image://theme/icon-m-right";
                    default:
                        return "image://theme/icon-m-search";
                    }
                }
                highlighted: suggestion.highlighted
            }
            Column {
                anchors {
                    left: kindIcon.right
                    leftMargin: Theme.paddingMedium
                    right: parent.right
                    rightMargin: Theme.horizontalPageMargin
                    verticalCenter: parent.verticalCenter
                }

                Label {
                    width: parent.width
                    text: suggestion.actionTitle
                    truncationMode: TruncationMode.Fade
                    color: suggestion.highlighted ? Theme.highlightColor : Theme.primaryColor
                }
                Label {
                    width: parent.width
                    visible: text !== ""
                    text: suggestion.modelData.subtitle
                    font.pixelSize: Theme.fontSizeExtraSmall
                    truncationMode: TruncationMode.Fade
                    color: suggestion.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                }
            }
        }

        VerticalScrollDecorator {}
    }

    Rectangle {
        id: toolbar

        objectName: "toolbar"
        enabled: !matches.panelOpen
        visible: !matches.starting
        width: parent.width
        height: Theme.itemSizeMedium
        // Animating y itself would also animate page resizes.
        property real offset: root.toolbarOpen ? 0 : height

        y: parent.height - height + offset
        color: root.browser.isPrivateMode ? Theme.highlightDimmerColor : Theme.overlayBackgroundColor

        Behavior on offset {
            NumberAnimation {
                duration: 200
                easing.type: Easing.InOutQuad
            }
        }

        Rectangle {
            objectName: "progressBar"
            width: root.loading ? parent.width * Math.max(root.tab.loadProgress, 5) / 100 : 0
            height: Math.max(2, Math.round(Theme.pixelRatio * 3))
            visible: root.loading
            color: Theme.highlightColor
        }

        Row {
            id: buttons

            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            visible: !root.browser.editingAddress

            TabCountButton {
                objectName: "tabsButton"
                width: Theme.itemSizeSmall
                height: Theme.itemSizeSmall
                count: root.browser.tabs.count
                onClicked: root.showTabs()
            }
            IconButton {
                id: backButton

                objectName: "backButton"
                width: Theme.itemSizeSmall
                icon.source: "image://theme/icon-m-back"
                enabled: root.tab !== null && root.tab.canGoBack === true
                Accessible.name: qsTr("Back")
                onClicked: root.browser.goBack()
            }
            BackgroundItem {
                id: addressButton

                readonly property string badge: root.tab ? Logic.schemeBadge(root.tab.url) : "none"
                readonly property string host: root.tab && !root.tab.isNewTab ? Logic.displayHost(root.tab.url) : ""

                objectName: "addressButton"
                width: parent.width - 3 * Theme.itemSizeSmall
                height: Theme.itemSizeSmall
                Accessible.name: qsTr("Address: %1").arg(host || placeholder.text)
                onClicked: root.startEditing()

                Row {
                    anchors.centerIn: parent
                    spacing: Theme.paddingSmall

                    Icon {
                        objectName: "schemeIcon"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.browser.isPrivateMode || addressButton.badge !== "none"
                        source: root.browser.isPrivateMode ? "image://theme/icon-s-privacy" : addressButton.badge === "secure" ? "image://theme/icon-s-lock" : "image://theme/icon-s-warning"
                        color: addressButton.badge === "insecure" ? Theme.errorColor : Theme.secondaryColor
                    }
                    Label {
                        id: placeholder

                        objectName: "hostLabel"
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, addressButton.width - 2 * Theme.paddingMedium - Theme.iconSizeSmall)
                        text: addressButton.host || (root.browser.isPrivateMode ? qsTr("Private browsing") : qsTr("Search or enter address"))
                        color: addressButton.host ? (addressButton.highlighted ? Theme.highlightColor : Theme.primaryColor) : Theme.secondaryColor
                        truncationMode: TruncationMode.Fade
                    }
                }
            }
            IconButton {
                objectName: "menuButton"
                width: Theme.itemSizeSmall
                icon.source: "image://theme/icon-m-menu"
                Accessible.name: qsTr("Menu")
                onClicked: root.toggleMenu()
            }
        }

        SearchField {
            id: addressField

            objectName: "addressField"
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            visible: root.browser.editingAddress
            placeholderText: qsTr("Search or enter address")
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | (root.browser.isPrivateMode ? Qt.ImhSensitiveData : 0)
            Keys.forwardTo: [matches]
            EnterKey.iconSource: "image://theme/icon-m-enter-accept"
            EnterKey.onClicked: matches.reviewing ? matches.browserAction("acceptMatch", matches.revision) : root.open(text)
        }
    }

    // Above the toolbar, so the panel docks onto it rather than under it.
    Item {
        anchors {
            top: parent.top
            bottom: toolbar.top
            left: parent.left
            right: parent.right
        }

        MouseArea {
            objectName: "menuDimmer"
            anchors.fill: parent
            visible: menuPanel.expanded
            onClicked: menuPanel.hide()

            Rectangle {
                anchors.fill: parent
                color: Theme.rgba(Theme.overlayBackgroundColor, Theme.opacityOverlay)
            }
        }

        DockedPanel {
            id: menuPanel

            objectName: "menuPanel"
            width: parent.width
            height: menuColumn.height
            dock: Dock.Bottom

            Column {
                id: menuColumn

                width: parent.width
                topPadding: Theme.paddingMedium

                MenuRow {
                    objectName: "newTabRow"
                    iconSource: "image://theme/icon-m-add"
                    text: qsTr("New tab")
                    onClicked: {
                        menuPanel.hide();
                        root.browser.createNewTab();
                    }
                }
                MenuRow {
                    objectName: "privateRow"
                    iconSource: "image://theme/icon-m-privacy"
                    text: root.browser.isPrivateMode ? qsTr("Leave private browsing") : qsTr("Private browsing")
                    onClicked: {
                        menuPanel.hide();
                        root.browser.setPrivateMode(!root.browser.isPrivateMode);
                    }
                }
                MenuRow {
                    objectName: "bookmarksRow"
                    iconSource: "image://theme/icon-m-favorite-selected"
                    text: qsTr("Bookmarks")
                    onClicked: root.showPage("BookmarksPage.qml")
                }
                MenuRow {
                    objectName: "historyRow"
                    iconSource: "image://theme/icon-m-history"
                    text: qsTr("History")
                    onClicked: root.showPage("HistoryPage.qml")
                }
                MenuRow {
                    objectName: "settingsRow"
                    iconSource: "image://theme/icon-m-settings"
                    text: qsTr("Settings")
                    onClicked: root.showPage("SettingsPage.qml")
                }

                // Page tools sit nearest the toolbar, as in Sailfish Browser.
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: Theme.itemSizeMedium

                    IconButton {
                        objectName: "forwardButton"
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.itemSizeLarge
                        icon.source: "image://theme/icon-m-forward"
                        enabled: root.tab !== null && root.tab.canGoForward === true
                        Accessible.name: qsTr("Forward")
                        onClicked: {
                            menuPanel.hide();
                            root.browser.goForward();
                        }
                    }
                    IconButton {
                        objectName: "bookmarkButton"
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.itemSizeLarge
                        enabled: !root.browser.isPrivateMode && root.tab !== null && Logic.schemeBadge(root.tab.url) !== "none"
                        icon.source: root.bookmarked ? "image://theme/icon-m-favorite-selected" : "image://theme/icon-m-favorite"
                        Accessible.name: root.bookmarked ? qsTr("Remove bookmark") : qsTr("Bookmark this page")
                        onClicked: root.browser.toggleBookmark()
                    }
                    IconButton {
                        objectName: "reloadButton"
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.itemSizeLarge
                        icon.source: root.loading ? "image://theme/icon-m-close" : "image://theme/icon-m-refresh"
                        Accessible.name: root.loading ? qsTr("Stop loading") : qsTr("Reload")
                        onClicked: {
                            menuPanel.hide();
                            root.browser.reloadOrStop();
                        }
                    }
                }
            }
        }
    }
}
