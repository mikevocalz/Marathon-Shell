pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import "../CalendarLogic.js" as Logic
import "../components"

Page {
    id: page

    property var app
    readonly property var shown: Logic.sorted(app.events)

    SilicaListView {
        id: view

        objectName: "agendaView"
        anchors.fill: parent
        model: page.shown
        header: Column {
            width: view.width

            PageHeader {
                title: qsTr("All events")
            }
            Label {
                objectName: "calendarLoadNotice"
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                // With no events the placeholder below says it instead.
                visible: text !== "" && page.shown.length > 0
                text: page.app.accountNotice
                wrapMode: Text.Wrap
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeSmall
                bottomPadding: Theme.paddingMedium
            }
        }
        // Past events stay above; open where today's begin.
        Component.onCompleted: {
            const i = Logic.firstFrom(page.shown, Logic.dateKey(new Date()));
            if (i > 0)
                positionViewAtIndex(i, ListView.Beginning);
        }

        PullDownMenu {
            MenuItem {
                objectName: "searchItem"
                text: qsTr("Search")
                onClicked: pageStack.push(Qt.resolvedUrl("SearchPage.qml"), {
                    app: page.app
                })
            }
            MenuItem {
                objectName: "newEventItem"
                text: qsTr("New event")
                onClicked: page.app.newEvent(new Date())
            }
        }

        LoadingState {
            objectName: "agendaLoading"
            running: page.shown.length === 0 && page.app.syncedState === "loading"
            text: qsTr("Loading events")
        }

        PermissionState {
            objectName: "agendaPermission"
            enabled: page.shown.length === 0 && page.app.syncedState === "denied"
            text: qsTr("Calendar can't see your account events")
            hintText: qsTr("Allow Calendar access in Settings › Apps.")
            actionText: qsTr("Open Settings")
            onRequestAccess: page.app.openAccessSettings()
        }

        ErrorState {
            objectName: "agendaError"
            enabled: page.shown.length === 0 && page.app.syncedState === "unavailable"
            text: qsTr("Couldn't refresh account calendars")
            onRetry: page.app.refreshSynced()
        }

        EmptyState {
            objectName: "placeholder"
            enabled: page.shown.length === 0 && !page.app.accountsPending
            text: qsTr("No events")
            hintText: qsTr("Pull down to add one")
        }

        delegate: Column {
            id: entry

            required property var modelData
            required property int index

            width: view.width

            SectionHeader {
                visible: entry.index === 0 || page.shown[entry.index - 1].date !== entry.modelData.date
                text: page.app.dateText(entry.modelData)
            }
            EventItem {
                app: page.app
                modelData: entry.modelData
            }
        }

        VerticalScrollDecorator {}
    }
}
