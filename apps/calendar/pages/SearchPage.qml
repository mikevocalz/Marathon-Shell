pragma ComponentBehavior: Bound
import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import "../CalendarLogic.js" as Logic
import "../components"

Page {
    id: page

    property var app
    property string query: ""
    readonly property var results: Logic.search(app.events, query)

    objectName: "searchPage"

    SilicaListView {
        id: view

        objectName: "searchView"
        anchors.fill: parent
        model: page.results
        header: Column {
            width: view.width

            Connections {
                target: page
                function onStatusChanged() {
                    if (page.status === PageStatus.Active && page.Window.activeFocusItem === page)
                        searchField.forceActiveFocus();
                }
            }

            PageHeader {
                title: qsTr("Search")
            }
            SearchField {
                id: searchField

                objectName: "searchField"
                width: parent.width
                placeholderText: qsTr("Search events")
                onTextChanged: page.query = text
                EnterKey.iconSource: "image://theme/icon-m-enter-close"
                EnterKey.onClicked: focus = false
            }
        }

        readonly property bool noMatches: page.results.length === 0 && page.query.trim() !== ""

        LoadingState {
            objectName: "searchLoading"
            running: view.noMatches && page.app.syncedState === "loading"
            text: qsTr("Loading events")
        }

        PermissionState {
            objectName: "searchPermission"
            enabled: view.noMatches && page.app.syncedState === "denied"
            text: qsTr("Calendar can't see your account events")
            hintText: qsTr("Allow Calendar access in Settings › Apps.")
            actionText: qsTr("Open Settings")
            onRequestAccess: page.app.openAccessSettings()
        }

        ErrorState {
            objectName: "searchError"
            enabled: view.noMatches && page.app.syncedState === "unavailable"
            text: qsTr("Couldn't refresh account calendars")
            hintText: qsTr("Only the events already loaded were searched.")
            onRetry: page.app.refreshSynced()
        }

        EmptyState {
            objectName: "placeholder"
            enabled: page.results.length === 0 && !(view.noMatches && page.app.accountsPending)
            text: page.query.trim() === "" ? qsTr("Search your events") : qsTr("No matching events")
            hintText: page.query.trim() === "" ? qsTr("Type part of an event's title") : qsTr("Try a different word")
        }

        delegate: EventItem {
            app: page.app
            showDate: true
        }

        VerticalScrollDecorator {}
    }
}
