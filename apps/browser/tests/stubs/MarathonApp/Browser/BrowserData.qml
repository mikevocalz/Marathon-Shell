pragma Singleton
import QtQuick

QtObject {
    readonly property bool searchAvailable: false

    function clearCookiesAndCache(profile) {
        return profile !== null;
    }
}
