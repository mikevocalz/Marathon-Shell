pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: start
    required property bool dark
    required property bool privateMode
    property date now: new Date()
    readonly property real ratio: width / Math.max(1, height)
    readonly property string aspect: ratio > 1.25 ? "-rotated" : ratio > 1 ? "-wide" : ratio > 0.8 ? "-compact" : ""
    readonly property color ink: dark ? "#f8f1df" : "#253b39"
    readonly property int clockSize: Math.round(Math.min(154, width * 0.21, height * 0.157))
    Timer {
        interval: Math.max(1000, 60000 - start.now.getSeconds() * 1000)
        running: start.visible && Qt.application.state === Qt.ApplicationActive
        repeat: true
        onTriggered: start.now = new Date()
        onRunningChanged: if (running)
            start.now = new Date()
    }
    Image {
        anchors.fill: parent
        fillMode: Image.PreserveAspectCrop
        verticalAlignment: Image.AlignTop
        source: "qrc:/shuri/" + (start.dark ? "night" : "day") + start.aspect + ".png"
        cache: false
        Accessible.ignored: true
    }
    FontLoader {
        id: serif
        source: "qrc:/shuri/Clock.ttf"
    }
    Text {
        id: clock
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round(start.height * (start.ratio > 1 ? 0.044 : 0.085))
        text: Qt.formatTime(start.now, "hh:mm")
        font.family: serif.name
        font.pixelSize: start.clockSize
        font.letterSpacing: -0.065 * start.clockSize
        color: start.ink
        Accessible.role: Accessible.StaticText
        Accessible.name: start.now.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: clock.y + start.clockSize + 6
        width: parent.width - 40
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: Math.round(Math.min(21, Math.max(16, start.height * 0.022)))
        font.letterSpacing: 2.6
        font.weight: Font.DemiBold
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 14
        text: (start.privateMode ? qsTr("Private tab") : Qt.formatDate(start.now, "dddd, MMMM d")).toUpperCase()
        color: start.ink
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
}
