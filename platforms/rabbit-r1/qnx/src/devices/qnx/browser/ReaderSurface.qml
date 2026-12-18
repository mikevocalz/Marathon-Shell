pragma ComponentBehavior: Bound
import QtQuick
import Marathon.Reader 1.0
import "Tron.js" as Theme
Flickable {
    id: reader
    property color ink: Theme.text
    property color mutedInk: Theme.textMuted
    property real fontScale: 1
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: body.height + 24
    property string article: ""
    property var links: []
    property var buttons: []
    property bool partial: false
    signal loaded(string address, string title)
    signal failed(string message)
    signal follow(string address)
    property bool navigating: false
    function navigate(address) {
        cancelFlick()
        navigating = true
        source.load(address)
    }
    function stop() { source.cancel() }
    function step(amount) { pan(amount*68) }
    function pan(pixels) {
        cancelFlick()
        contentY = Math.max(0, Math.min(contentHeight-height, contentY+pixels))
    }
    PageReader {
        id: source
        onLoaded: (address,title,text,links,buttons,partial) => {
            reader.buttons = buttons
            reader.partial = partial
            reader.article = text
            reader.links = links
            // A button can redraw the current document without navigating.
            if (reader.navigating) reader.contentY = 0
            reader.navigating = false
            reader.returnToBounds()
            reader.loaded(address,title)
        }
        onFailed: message => reader.failed(message)
    }
    Column {
        id: body
        x: 10; y: 12; width: reader.width-20
        spacing: 12
        Text {
            width: parent.width
            text: reader.article; textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 22*reader.fontScale; lineHeight: 1.18; color: reader.ink
        }
        Repeater {
            model: reader.buttons
            delegate: TronButton {
                required property string modelData
                required property int index
                width: body.width
                label: modelData
                onClicked: source.activate(index)
            }
        }
        Text {
            width: parent.width
            visible: reader.partial
            text: "Some scripts could not run."
            wrapMode: Text.Wrap
            font.pixelSize: 16; color: reader.mutedInk
        }
        Text {
            visible: reader.links.length > 0
            text: "Links"; font.pixelSize: 18; font.weight: Font.DemiBold; color: reader.mutedInk
        }
        Repeater {
            model: reader.links
            delegate: Rectangle {
                required property var modelData
                width: body.width; height: 62
                radius: Theme.controlRadius; color: Theme.surfaceRaised
                Column {
                    anchors.verticalCenter: parent.verticalCenter; x: 12; width: parent.width-24
                    Text { width: parent.width; text: modelData.label; font.pixelSize: 17; textFormat: Text.PlainText; elide: Text.ElideRight; color: Theme.primary }
                    Text { width: parent.width; text: modelData.url; font.pixelSize: 13; textFormat: Text.PlainText; elide: Text.ElideRight; color: reader.mutedInk }
                }
                MouseArea { anchors.fill: parent; onClicked: reader.follow(parent.modelData.url) }
            }
        }
    }
}
