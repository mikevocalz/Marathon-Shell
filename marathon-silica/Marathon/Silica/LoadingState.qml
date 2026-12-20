import QtQuick
import Sailfish.Silica as S

// A read or scan in progress. Name the thing in the -ing form:
// "Loading messages", "Looking for photos".
S.BusyLabel {
    objectName: "loadingState"
    Accessible.role: Accessible.StaticText
    Accessible.name: text
    Accessible.ignored: !running
}
