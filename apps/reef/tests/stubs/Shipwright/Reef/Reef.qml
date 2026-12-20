pragma Singleton
import QtQuick

QtObject {
    property string searchText: ""
    property string lastError: ""
    property bool busy: false
    property int refreshes: 0
    readonly property ListModel catalogueModel: ListModel {}
    readonly property ListModel browseModel: ListModel {}
    readonly property ListModel licenceModel: ListModel {}

    function refresh() {
        refreshes++;
    }
    function browse(kind, id) {
    }
    function refreshLicences() {
    }
    function removeLicence(appId) {
    }
}
