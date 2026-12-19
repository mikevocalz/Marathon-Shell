pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQml.Models
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import "../MailLogic.js" as Logic

Page {
    id: page

    property var app
    readonly property var mail: app.mail
    readonly property string syncState: app.serviceAvailable ? mail.syncState : ""
    readonly property int count: app.hasAccount ? messages.items.count : 0
    readonly property int shown: messages.count
    readonly property bool syncing: app.hasAccount && syncState === "syncing"
    readonly property bool waiting: app.hasAccount && count === 0 && syncState !== "idle" && syncState !== "error"
    property bool searching: false
    property string query: ""
    // Past this the server isn't answering; stop spinning and say so.
    property bool timedOut: false
    readonly property bool loading: waiting && !timedOut
    readonly property bool syncFailed: app.hasAccount && (syncState === "error" || (waiting && timedOut))
    // The server turned the password down, so syncing again won't help.
    readonly property bool signInFailed: syncFailed && syncState === "error" && mail.lastErrorReason === "login"
    // From the expanded size class an opened message reads beside the list
    // (the Notes workspace pattern); below it the message is pushed.
    readonly property bool splitView: expandedOrWider
    readonly property real listWidth: splitView ? Math.min(width * 0.4, Theme.itemSizeLarge * 7) : width
    readonly property MailMessagePage detailPage: detailStack.currentPage as MailMessagePage

    function refilter() {
        for (let i = 0; i < messages.items.count; ++i) {
            const entry = messages.items.get(i);
            entry.inMatches = Logic.matchesMessage(entry.model, query);
        }
    }

    // Folders sit one page forward, as Jolla Email's folder view does.
    function attachAccounts() {
        if (status === PageStatus.Active && app.hasAccount && !pageStack.nextPage(page))
            pageStack.pushAttached(Qt.resolvedUrl("AccountsPage.qml"), {
                app: app
            });
    }

    // Shows a message in the detail pane, replacing the one open there.
    function showInDetail(id, accountId) {
        const properties = {
            app: app,
            messageId: id,
            accountId: accountId
        };
        if (detailStack.depth > 0)
            return detailStack.replace(Qt.resolvedUrl("MailMessagePage.qml"), properties, PageStackAction.Immediate);
        return detailStack.push(Qt.resolvedUrl("MailMessagePage.qml"), properties, PageStackAction.Immediate);
    }

    function closeDetail() {
        detailStack.clear();
    }

    // A resize across the expanded breakpoint keeps the open message: it
    // moves between the detail pane and a pushed page.
    function moveOpenMessage() {
        if (splitView) {
            const top = pageStack.currentPage as MailMessagePage;
            if (!top || pageStack.previousPage(top) !== page)
                return;
            const id = top.messageId;
            const accountId = top.accountId;
            pageStack.pop(page, PageStackAction.Immediate);
            showInDetail(id, accountId);
        } else if (detailPage) {
            const id = detailPage.messageId;
            const accountId = detailPage.accountId;
            closeDetail();
            app.openMessage(id, accountId);
        }
    }

    function remorseMove(kind) {
        remorse.execute(kind === "archive" ? qsTr("Archived") : qsTr("Deleted"), function () {
            page.app.commitPendingMove();
        });
    }

    objectName: "inboxPage"
    onSyncStateChanged: timedOut = false
    onSplitViewChanged: Qt.callLater(moveOpenMessage)
    onStatusChanged: attachAccounts()
    onQueryChanged: refilter()
    onSearchingChanged: if (!searching)
        query = ""

    Timer {
        objectName: "syncTimeout"
        interval: 15000
        running: page.loading
        onTriggered: page.timedOut = true
    }

    Connections {
        target: page.app
        function onHasAccountChanged() {
            page.attachAccounts();
        }
    }

    RemorsePopup {
        id: remorse

        objectName: "remorse"
        onCanceled: page.app.cancelPendingMove()
    }

    Component {
        id: header

        Column {
            width: page.listWidth

            PageHeader {
                title: page.app.hasAccount ? page.mail.currentFolderName || qsTr("Inbox") : qsTr("Mail")
                description: page.app.hasAccount ? Logic.headerDescription(page.mail.currentAccountName, page.mail.unreadCount, page.mail.outboxCount) : ""
            }
            Label {
                textFormat: Text.PlainText
                objectName: "syncError"
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.syncFailed && page.count > 0
                text: qsTr("Couldn't check for new mail. Check your connection, then pull down to sync.")
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.errorColor
                bottomPadding: Theme.paddingMedium
            }
        }
    }

    // Outside the view: a list view moves focus to its current item whenever its model changes.
    Column {
        id: searchBar

        width: page.listWidth
        visible: page.searching

        Loader {
            width: parent.width
            sourceComponent: header
        }
        SearchField {
            objectName: "searchField"
            width: parent.width
            placeholderText: qsTr("Search mail")
            onTextChanged: page.query = text
            onVisibleChanged: if (visible)
                forceActiveFocus()
            else
                text = ""
            EnterKey.iconSource: "image://theme/icon-m-enter-close"
            EnterKey.onClicked: focus = false
        }
    }

    Component {
        id: messageDelegate

        ListItem {
            id: item

            required property var model
            readonly property string messageId: model.reference ? "message:" + model.reference : String(model.messageId)
            readonly property bool unread: model.unread === true
            readonly property bool attachment: model.hasAttachment == true
            readonly property bool selected: page.detailPage !== null && page.detailPage.messageId === messageId

            hidden: messageId === page.app.pendingMoveId
            contentHeight: Math.max(Theme.itemSizeExtraLarge, messageLabels.height + 2 * Theme.paddingMedium)
            Accessible.name: (unread ? qsTr("Unread") + ", " : "") + (model.from || "") + ", " + (model.subject || "")
            onClicked: page.app.openMessage(messageId)
            menu: ContextMenu {
                MenuItem {
                    objectName: "readItem"
                    text: item.unread ? qsTr("Mark as read") : qsTr("Mark as unread")
                    onClicked: page.mail.markAsRead(item.messageId, item.unread)
                }
                MenuItem {
                    objectName: "archiveItem"
                    text: qsTr("Archive")
                    onClicked: item.remorseAction(qsTr("Archived"), function () {
                        page.app.move(item.messageId, "archive");
                    })
                }
                MenuItem {
                    objectName: "deleteItem"
                    text: qsTr("Delete")
                    onClicked: item.remorseDelete(function () {
                        page.app.move(item.messageId, "trash");
                    })
                }
            }

            Rectangle {
                objectName: "selectedMarker"
                anchors.fill: parent
                visible: item.selected && !item.highlighted
                color: Theme.rgba(Theme.highlightBackgroundColor, Theme.highlightBackgroundOpacity)
            }
            Rectangle {
                objectName: "unreadMarker"
                visible: item.unread
                width: Theme.paddingSmall
                height: parent.height - 2 * Theme.paddingLarge
                anchors.verticalCenter: parent.verticalCenter
                radius: width / 2
                color: Theme.highlightColor
            }
            Column {
                id: messageLabels

                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.paddingSmall

                GridLayout {
                    width: parent.width
                    columns: sender.implicitWidth + metadata.implicitWidth + columnSpacing <= width ? 2 : 1
                    columnSpacing: Theme.paddingMedium
                    rowSpacing: Theme.paddingSmall

                    Label {
                        id: sender
                        textFormat: Text.PlainText

                        objectName: "messageSender"
                        Layout.fillWidth: true
                        text: item.model.from || ""
                        wrapMode: Text.Wrap
                        color: item.unread || item.highlighted ? Theme.highlightColor : Theme.primaryColor
                    }
                    RowLayout {
                        id: metadata

                        Layout.fillWidth: parent.columns === 1
                        spacing: Theme.paddingSmall

                        Icon {
                            visible: item.attachment
                            source: "image://theme/icon-s-attach"
                            color: item.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                        }
                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: item.model.timestamp || ""
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontSizeExtraSmall
                            color: item.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                        }
                    }
                }
                Label {
                    textFormat: Text.PlainText
                    objectName: "messageSubject"
                    width: parent.width
                    text: item.model.subject || qsTr("(No subject)")
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontSizeSmall
                    color: item.highlighted ? Theme.highlightColor : Theme.primaryColor
                }
                Label {
                    textFormat: Text.PlainText
                    objectName: "messagePreview"
                    width: parent.width
                    text: String(item.model.snippet || "").replace(/\s+/g, " ").trim()
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: item.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                }
            }
        }
    }

    DelegateModel {
        id: messages

        model: page.app.hasAccount ? page.mail.messages : null
        groups: DelegateModelGroup {
            name: "matches"
        }
        filterOnGroup: page.query.trim() === "" ? "items" : "matches"
        items.onCountChanged: page.refilter()
        delegate: messageDelegate
    }

    SilicaListView {
        id: view

        objectName: "messageView"
        anchors {
            top: page.searching ? searchBar.bottom : parent.top
            left: parent.left
            bottom: parent.bottom
        }
        width: page.listWidth
        clip: page.searching || page.splitView
        model: messages
        header: page.searching ? null : header

        PullDownMenu {
            objectName: "pulley"
            visible: page.app.serviceAvailable
            busy: page.syncing

            MenuItem {
                objectName: "accountsItem"
                visible: !page.app.hasAccount
                text: qsTr("Add account")
                onClicked: pageStack.push(Qt.resolvedUrl("AddAccountPage.qml"), {
                    app: page.app
                })
            }
            MenuItem {
                objectName: "searchItem"
                visible: page.app.hasAccount
                text: page.searching ? qsTr("Hide search") : qsTr("Search")
                onClicked: page.searching = !page.searching
            }
            MenuItem {
                objectName: "syncItem"
                visible: page.app.hasAccount
                text: page.syncing ? qsTr("Syncing…") : qsTr("Sync")
                enabled: !page.syncing
                onClicked: {
                    if (page.syncing)
                        return;
                    page.timedOut = false;
                    page.mail.refresh();
                }
            }
            MenuItem {
                objectName: "draftItem"
                visible: page.app.hasAccount && page.app.drafts.length > 0
                text: page.app.drafts.length === 1 ? qsTr("Continue draft") : qsTr("Drafts")
                onClicked: page.app.continueDraft()
            }
            MenuItem {
                objectName: "newMessageItem"
                visible: page.app.hasAccount
                text: qsTr("New message")
                onClicked: page.app.compose()
            }
        }

        ViewPlaceholder {
            objectName: "placeholder"
            // Centred in the list, not the window, when the detail pane is open.
            x: view.originX
            enabled: !page.loading && page.shown === 0
            text: page.query.trim() !== "" && page.count > 0 ? qsTr("No matching messages") : !page.app.serviceAvailable ? qsTr("Mail isn't available") : !page.app.hasAccount ? qsTr("No mail accounts") : page.signInFailed ? qsTr("Couldn't sign in to %1").arg(page.mail.currentAccountName) : page.syncFailed ? qsTr("Couldn't load your mail") : page.app.folderKind === "inbox" ? qsTr("Inbox zero") : page.app.folderKind === "outbox" ? qsTr("Nothing waiting to send") : qsTr("No messages")
            hintText: page.query.trim() !== "" && page.count > 0 ? qsTr("Try a different word") : !page.app.serviceAvailable ? qsTr("Close Mail and open it again. If that doesn't help, restart your phone.") : !page.app.hasAccount ? qsTr("Pull down to add one") : page.signInFailed ? qsTr("Check the password in Settings › Accounts.") : page.syncFailed ? qsTr("Check your connection, then pull down to sync") : page.app.folderKind === "inbox" ? qsTr("All caught up") : ""
        }

        BusyLabel {
            objectName: "busy"
            running: page.loading
            text: qsTr("Checking for mail")
        }

        VerticalScrollDecorator {}
    }

    Rectangle {
        anchors {
            top: parent.top
            bottom: parent.bottom
            left: view.right
        }
        width: Theme.pixelRatio
        color: Theme.rgba(Theme.primaryColor, Theme.opacityFaint)
        visible: page.splitView
    }

    Item {
        id: detailPane

        objectName: "detailPane"
        anchors {
            top: parent.top
            bottom: parent.bottom
            right: parent.right
        }
        width: page.width - page.listWidth - Theme.pixelRatio
        visible: page.splitView
        clip: true

        PageStack {
            id: detailStack

            objectName: "detailStack"
            anchors.fill: parent
        }

        SilicaFlickable {
            id: detailEmpty

            anchors.fill: parent
            visible: detailStack.depth === 0

            EmptyState {
                objectName: "detailPlaceholder"
                flickable: detailEmpty
                x: detailEmpty.originX
                enabled: page.splitView && detailStack.depth === 0 && page.count > 0
                text: qsTr("Choose a message")
                hintText: qsTr("It opens here, beside the list")
            }
        }
    }
}
