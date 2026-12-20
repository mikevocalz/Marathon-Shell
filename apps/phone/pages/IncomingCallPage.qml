import QtQuick
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Marathon.Platform 1.0
import "../Phone.js" as Phone

Page {
    id: root

    property var phone

    // The call actions stay one group. On a tablet or desktop window the
    // column is capped at Keel's large button width (444 at pixelRatio 1)
    // times 1.5 and centred, instead of spreading Message and Decline to the
    // window edges. Theme.dp keeps the cap independent of the screen width.
    readonly property real actionColumnWidth: Math.min(width - 2 * Theme.horizontalPageMargin, Theme.dp(666))

    backNavigation: false

    SilicaFlickable {
        objectName: "callInfo"
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            bottom: actions.top
            bottomMargin: Theme.paddingLarge
        }
        clip: true
        contentHeight: callerInfo.height + 2 * Theme.paddingLarge

        Column {
            id: callerInfo
            x: Theme.horizontalPageMargin
            y: Theme.paddingLarge
            width: parent.width - 2 * x
            spacing: Theme.paddingMedium

            Label {
                textFormat: Text.PlainText
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Incoming call")
                wrapMode: Text.Wrap
                color: Theme.highlightColor
            }
            Label {
                id: callerLabel

                // Width of the widest word at fontSizeHuge. The name shrinks
                // until that word fits, down to fontSizeExtraLarge, so lines
                // break between words ("Internationa / l" on a 412 px
                // clamshell otherwise). Only a word too wide even at the
                // smallest size may break inside itself.
                readonly property real widestWord: {
                    let widest = 0;
                    for (const word of text.split(/\s+/))
                        widest = Math.max(widest, callerMetrics.advanceWidth(word));
                    return widest;
                }
                readonly property bool wordsFit: widestWord * font.pixelSize / Theme.fontSizeHuge <= width

                textFormat: Text.PlainText
                objectName: "callerLabel"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.phone.callName || Phone.format(root.phone.callNumber) || qsTr("Unknown number")
                font.pixelSize: widestWord > width ? Math.max(Theme.fontSizeExtraLarge, Math.floor(Theme.fontSizeHuge * width / widestWord)) : Theme.fontSizeHuge
                font.weight: Font.Light
                wrapMode: wordsFit ? Text.WordWrap : Text.WrapAtWordBoundaryOrAnywhere
                Accessible.role: Accessible.Heading

                FontMetrics {
                    id: callerMetrics

                    font.family: callerLabel.font.family
                    font.weight: callerLabel.font.weight
                    font.pixelSize: Theme.fontSizeHuge
                }
            }
            Label {
                textFormat: Text.PlainText
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: root.phone.callName.length > 0
                text: Phone.format(root.phone.callNumber)
                wrapMode: Text.Wrap
                color: Theme.secondaryColor
            }
        }

        VerticalScrollDecorator {}
    }

    Grid {
        id: actions

        objectName: "callActions"
        width: root.actionColumnWidth
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: answerButton.top
            bottomMargin: Theme.paddingLarge
        }
        columns: root.phone.callNumber.length > 0 && messageAction.minimumColumnWidth + declineAction.minimumColumnWidth + columnSpacing <= width ? 2 : 1
        columnSpacing: Theme.paddingLarge
        rowSpacing: Theme.paddingSmall

        LabelledButton {
            id: messageAction

            name: "message"
            width: actions.columns === 2 ? (actions.width - actions.columnSpacing) / 2 : actions.width
            inlineLabel: actions.columns === 1
            visible: root.phone.callNumber.length > 0
            icon: "image://theme/icon-m-message"
            text: qsTr("Message")
            accessibleName: qsTr("Decline and send a message to %1").arg(root.phone.callName || root.phone.callNumber)
            onClicked: {
                const number = root.phone.callNumber;
                Telephony.hangup();
                root.phone.closeCallPages();
                root.phone.sendMessage(number);
            }
        }
        LabelledButton {
            id: declineAction

            name: "decline"
            width: actions.columns === 2 ? (actions.width - actions.columnSpacing) / 2 : actions.width
            inlineLabel: actions.columns === 1
            icon: "image://theme/icon-m-end-call"
            text: qsTr("Decline")
            accessibleName: qsTr("Decline call from %1").arg(root.phone.callName || root.phone.callNumber)
            onClicked: {
                Telephony.hangup();
                root.phone.closeCallPages();
            }
        }
    }

    Button {
        id: answerButton

        objectName: "answerButton"
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: parent.bottom
            bottomMargin: 2 * Theme.paddingLarge
        }
        preferredWidth: Math.min(Theme.buttonWidthLarge, root.actionColumnWidth)
        // The one action that matters is drawn at itemSizeMedium (50 units),
        // not Keel's 35-unit default.
        implicitHeight: Theme.itemSizeMedium
        icon.source: "image://theme/icon-m-answer"
        text: qsTr("Answer")
        Accessible.name: qsTr("Answer call from %1").arg(root.phone.callName || root.phone.callNumber)
        onClicked: Telephony.answer()
    }

    component LabelledButton: Item {
        id: labelled

        property string name
        property string icon
        property string text
        property string accessibleName
        property bool inlineLabel: false
        readonly property real minimumColumnWidth: Math.max(button.width, labelMetrics.width)

        signal clicked

        width: Theme.itemSizeExtraLarge
        implicitHeight: inlineLabel ? Math.max(button.height, label.height) : button.height + label.height
        height: implicitHeight

        TextMetrics {
            id: labelMetrics

            font: label.font
            text: labelled.text
        }

        IconButton {
            id: button

            objectName: labelled.name + "Button"
            x: labelled.inlineLabel ? 0 : (parent.width - width) / 2
            y: labelled.inlineLabel ? (parent.height - height) / 2 : 0
            icon.source: labelled.icon
            Accessible.name: labelled.accessibleName
            onClicked: labelled.clicked()
        }
        Label {
            id: label

            objectName: labelled.name + "ActionLabel"
            textFormat: Text.PlainText
            x: labelled.inlineLabel ? button.width + Theme.paddingMedium : 0
            y: labelled.inlineLabel ? (parent.height - height) / 2 : button.height
            width: parent.width - x
            horizontalAlignment: labelled.inlineLabel ? Text.AlignLeft : Text.AlignHCenter
            text: labelled.text
            color: button.highlighted ? Theme.highlightColor : Theme.primaryColor
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.Wrap
            Accessible.ignored: true
        }
    }
}
