pragma ComponentBehavior: Bound
import QtQuick
import "Session.js" as Session

Item {
    id: start
    required property var owner
    required property real controlTop
    readonly property bool wide: width > height
    readonly property string aspect: wide ? (width / height > 1.25 ? "-rotated" : "-wide") : height / width < 1.25 ? "-compact" : ""
    readonly property color clockColor: owner.dark ? "#f8f1df" : "#253b39"
    readonly property bool compact: wide || height < 590
    readonly property bool expanded: Math.min(width, height) >= 700
    readonly property int clockSize: expanded ? Math.round(Math.min(154, height * 0.157)) : wide ? 74 : compact ? 88 : 96
    Image {
        anchors.fill: parent
        source: "art/" + (start.owner.dark ? "night" : "day") + start.aspect + ".png"
        fillMode: Image.PreserveAspectCrop
        verticalAlignment: start.expanded ? Image.AlignTop : Image.AlignVCenter
        cache: false
    }
    FontLoader {
        id: serif
        source: "art/Clock.ttf"
    }
    Text {
        id: clock
        anchors.horizontalCenter: parent.horizontalCenter
        y: start.expanded ? Math.round(start.height * (start.wide ? 0.044 : 0.085)) : start.wide ? 0 : start.compact ? 8 : 20
        text: start.owner.shell.clockSet ? start.owner.shell.timeText.replace(/\s*(AM|PM)$/i, "") : "–:––"
        color: start.clockColor
        font.family: serif.name
        font.pixelSize: start.clockSize
        font.letterSpacing: -0.065 * start.clockSize
        Accessible.name: start.owner.shell.clockSet ? start.owner.shell.timeText : "Clock not set"
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 32
        horizontalAlignment: Text.AlignHCenter
        y: clock.y + start.clockSize + 3
        font.pixelSize: (start.expanded ? 20 : start.wide ? 16 : 18) * Math.min(start.owner.textScale, 1.24)
        minimumPixelSize: 14
        fontSizeMode: Text.HorizontalFit
        font.letterSpacing: 2.6
        font.weight: Font.DemiBold
        color: start.clockColor
        text: (start.owner.tab.privateMode ? "Private tab" : start.owner.shell.clockSet ? Qt.formatDate(start.owner.shell.now, "dddd, MMMM d") : "").toUpperCase()
    }
    ListView {
        id: sites
        objectName: "startShortcuts"
        y: start.controlTop - 116
        height: 112
        x: start.owner.pad
        width: parent.width - 2 * x
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        model: start.owner.session.shortcuts.concat(start.owner.session.shortcuts.length < Session.maxShortcuts() ? [
            {
                title: "Add",
                url: ""
            }
        ] : [])
        currentIndex: start.owner.focusIndex < 6 ? -1 : start.owner.focusIndex - 6
        onCurrentIndexChanged: if (currentIndex >= 0)
            positionViewAtIndex(currentIndex, ListView.Contain)
        delegate: Item {
            id: site
            required property int index
            required property var modelData
            width: Math.max(88, sites.width / Math.min(5, sites.count))
            height: sites.height
            readonly property string key: Session.origin(modelData.url).replace(/^https?:\/\/(www\.)?/, "").split(".")[0]
            readonly property bool known: ["google", "youtube", "figma", "mobbin"].includes(key) && new RegExp("^https?://(www\\.)?" + key + "\\.com([/:]|$)").test(modelData.url)
            function choose() {
                if (modelData.url)
                    start.owner.visit(modelData.url);
                else
                    start.owner.panel.editShortcut(-1);
            }
            Accessible.name: modelData.url ? modelData.title : "Add shortcut"
            Accessible.role: Accessible.Button
            Accessible.onPressAction: choose()
            Rectangle {
                id: tile
                anchors.horizontalCenter: parent.horizontalCenter
                y: 3
                width: 74
                height: 74
                radius: 22
                color: !site.modelData.url ? "#39555c" : (site.key === "figma" || site.key === "mobbin") && site.known ? "#101112" : "#ffffff"
                border.width: start.owner.focusIndex === site.index + 6 || touch.pressed ? 4 : site.modelData.url ? 0 : 1
                border.color: start.owner.focusIndex === site.index + 6 || touch.pressed ? start.owner.aqua : "#87a6ab"
                Image {
                    anchors.centerIn: parent
                    width: 49
                    height: 49
                    source: site.known ? "art/" + site.key + ".png" : ""
                    fillMode: Image.PreserveAspectFit
                }
                Text {
                    visible: !site.known
                    anchors.centerIn: parent
                    text: site.modelData.url ? site.modelData.title.slice(0, 1).toUpperCase() : "+"
                    font.pixelSize: site.modelData.url ? 35 : 44
                    color: site.modelData.url ? "#0e3436" : "white"
                }
            }
            Text {
                x: 1
                y: tile.y + tile.height + 5
                width: parent.width - 2
                text: site.modelData.title
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: 17 * Math.min(1.2, start.owner.textScale)
                font.weight: Font.Medium
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }
            TapHandler {
                id: touch
                gesturePolicy: TapHandler.WithinBounds
                onTapped: site.choose()
                onLongPressed: start.owner.panel.editShortcut(site.modelData.url ? site.index : -1)
            }
        }
    }
}
