pragma Singleton
import QtQml

QtObject {
    property var history: []
    property var deleted: []
    property bool loaded: true
    property bool failed: false
    property int refreshes: 0

    function reset() {
        history = [];
        deleted = [];
        loaded = true;
        failed = false;
        refreshes = 0;
    }
    function refresh() {
        refreshes++;
    }
    function deleteCall(id) {
        deleted = deleted.concat([id]);
        history = history.filter(c => c.id !== id);
    }
    function clearHistory() {
        history = [];
    }
}
