import QtQuick
import "../../apps/phone/Phone.js" as Numbers
import "../../shell/qml/ui/PhosphorGlyphs.js" as Icons

Item {
    id: phone
    required property var shell
    required property string iconFont
    property string digits: ""
    property int cursor: -1
    property int tab: 0
    readonly property int status: shell.lineState
    readonly property bool busy: shell.callPresent
    readonly property bool incoming: status === 6
    readonly property bool valid: /^\+?[0-9]{5,15}$/.test(digits) && !Numbers.isEmergency(digits)
    readonly property var saved: shell.dataStore?.phoneSaved ?? []
    readonly property var recent: shell.dataStore?.phoneRecent ?? []
    readonly property var rows: tab === 1 ? recent : saved
    readonly property int gap: R1Theme.spacing.xs
    onStatusChanged: {
        cursor = -1;
        if (busy)
            tab = 0;
    }
    onTabChanged: cursor = -1
    function choose(i) {
        if (!enabled || !visible)
            return;
        if (busy) {
            if (i === 0 && incoming)
                shell.answerPhone();
            else if (i === 1 && status !== 8)
                shell.endPhone();
            return;
        }
        if (tab) {
            if (i >= 0 && i < rows.length) {
                digits = rows[i];
                tab = 0;
            }
            return;
        }
        if (i === 12)
            digits = digits.slice(0, -1);
        else if (i === 13) {
            if (valid && status === 3 && shell.startPhone(digits))
                shell.commit({
                    phoneRecent: [digits].concat(recent).slice(0, 30)
                });
        } else if (i === 14 && valid) {
            shell.commit({
                phoneSaved: saved.includes(digits) ? saved.filter(n => n !== digits) : [digits].concat(saved).slice(0, 30)
            });
        } else if (i >= 0 && i < 12 && digits.length < (digits.startsWith("+") ? 16 : 15))
            digits += "123456789*0#"[i];
    }
    function step(delta) {
        if (!delta) {
            if (cursor >= 0)
                choose(cursor);
            return;
        }
        const min = busy && !incoming ? 1 : 0;
        cursor = Math.min(busy ? 1 : tab ? rows.length - 1 : 14, Math.max(min, cursor < 0 ? min : cursor + delta));
        if (tab && cursor >= 0)
            list.positionViewAtIndex(cursor, ListView.Contain);
        else if (!tab)
            pad.contentY = cursor >= 12 ? Math.max(0, pad.contentHeight - pad.height) : 0;
    }
    component Key: Rectangle {
        id: key
        required property string label
        required property int pos
        property string symbol: ""
        property string letters: ""
        property color fill: R1Theme.colors.onContent(0.08)
        width: tabs.height
        height: width
        radius: height / 2
        color: tap.pressed ? R1Theme.colors.tealHalo : fill
        opacity: enabled ? 1 : 0.48
        border.color: R1Theme.colors.accent
        border.width: phone.cursor === pos ? 2 : 0
        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.onPressAction: if (enabled && visible)
            phone.choose(pos)
        Column {
            anchors.centerIn: parent
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: key.symbol ? Icons.Glyphs[key.symbol] : key.label
                color: R1Theme.colors.textPrimary
                font.family: key.symbol ? phone.iconFont : R1Theme.typography.bodyFace
                font.pixelSize: Math.min(key.height * 0.44, R1Theme.typography.sizeTitle1)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: key.letters !== ""
                text: key.letters
                color: R1Theme.colors.textSecondary
                font.family: R1Theme.typography.bodyFace
                font.pixelSize: Math.min(key.height * 0.22, R1Theme.typography.sizeFootnote)
            }
        }
        TapHandler {
            id: tap
            onTapped: phone.choose(key.pos)
            onLongPressed: {
                if (!phone.busy && key.pos === 10 && !phone.digits)
                    phone.digits = "+";
                if (!phone.busy && key.pos === 12)
                    phone.digits = "";
            }
        }
    }
    Row {
        id: tabs
        visible: !phone.busy
        width: parent.width
        height: R1Theme.constants.touchTargetMinimum
        Repeater {
            model: [qsTr("Dialer"), qsTr("Call log"), qsTr("People")]
            delegate: Text {
                required property string modelData
                required property int index
                width: tabs.width / 3
                height: tabs.height
                text: modelData
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                color: phone.tab === index ? R1Theme.colors.accent : R1Theme.colors.textPrimary
                font.family: R1Theme.typography.bodyFace
                font.pixelSize: R1Theme.typography.sizeHeadline
                elide: Text.ElideRight
                Accessible.role: Accessible.PageTab
                Accessible.selected: phone.tab === index
                Accessible.onPressAction: phone.tab = index
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(parent.width, parent.contentWidth)
                    height: 1
                    color: parent.color
                    visible: phone.tab === parent.index
                }
                TapHandler {
                    onTapped: phone.tab = parent.index
                }
            }
        }
    }
    ListView {
        id: list
        visible: phone.tab !== 0
        anchors.fill: parent
        anchors.topMargin: tabs.height
        clip: true
        model: phone.rows
        delegate: Action {
            required property string modelData
            required property int index
            width: list.width
            label: Numbers.format(modelData)
            primary: index === phone.cursor
            onClicked: phone.choose(index)
        }
        Text {
            anchors.centerIn: parent
            visible: !list.count
            text: phone.tab === 1 ? qsTr("No outgoing calls") : qsTr("Use + to save a number")
            font.family: R1Theme.typography.bodyFace
            color: R1Theme.colors.textSecondary
        }
    }
    Flickable {
        id: pad
        visible: !phone.tab
        anchors.fill: parent
        anchors.topMargin: tabs.height
        contentHeight: column.height
        clip: true
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: column
            width: pad.width
            spacing: phone.gap
            Text {
                width: parent.width
                height: phone.busy ? pad.height / 3 : tabs.height
                text: phone.incoming ? qsTr("Incoming call") : Numbers.format(phone.busy ? phone.shell.callNumber : phone.digits) || (phone.busy ? qsTr("Phone") : qsTr("Enter number"))
                color: phone.digits || phone.busy ? R1Theme.colors.textPrimary : R1Theme.colors.accent
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                font.family: phone.digits ? R1Theme.typography.monoFace : R1Theme.typography.bodyFace
                font.pixelSize: R1Theme.typography.sizeTitle1
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: R1Theme.typography.sizeFootnote
            }
            Text {
                width: parent.width
                height: R1Theme.u(24)
                horizontalAlignment: Text.AlignHCenter
                color: R1Theme.colors.textSecondary
                font.family: R1Theme.typography.bodyFace
                font.pixelSize: R1Theme.typography.sizeFootnote
                text: !phone.busy && Numbers.isEmergency(phone.digits) ? qsTr("Emergency calls unsupported") : phone.shell.voiceLabel
            }
            Grid {
                id: keys
                visible: !phone.busy
                anchors.horizontalCenter: parent.horizontalCenter
                columns: 3
                rowSpacing: phone.gap
                columnSpacing: R1Theme.spacing.lg
                readonly property real diameter: Math.max(tabs.height, Math.min((pad.width - 2 * columnSpacing) / 3, (pad.height - 2 * tabs.height - R1Theme.u(24) - 6 * phone.gap) / 4))
                Repeater {
                    model: 12
                    Key {
                        required property int index
                        pos: index
                        width: keys.diameter
                        label: "123456789*0#"[index]
                        letters: ["", "abc", "def", "ghi", "jkl", "mno", "pqrs", "tuv", "wxyz", "", "+", ""][index]
                    }
                }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: R1Theme.spacing.sm
                Key {
                    pos: 12
                    visible: !phone.busy
                    symbol: "backspace"
                    label: qsTr("Delete")
                }
                Key {
                    pos: phone.incoming ? 0 : 13
                    visible: !phone.busy || phone.incoming
                    width: pad.width * 0.43
                    height: tabs.height
                    enabled: phone.incoming || (phone.status === 3 && phone.valid)
                    fill: "#007342"
                    label: phone.incoming ? qsTr("Answer") : qsTr("Call")
                }
                Key {
                    pos: 1
                    visible: phone.busy
                    width: pad.width * 0.43
                    height: tabs.height
                    enabled: phone.status !== 8
                    fill: "#ad3034"
                    label: phone.incoming ? qsTr("Decline") : qsTr("End")
                }
                Key {
                    pos: 14
                    visible: !phone.busy
                    enabled: phone.valid
                    symbol: phone.saved.includes(phone.digits) ? "minus" : "plus"
                    label: phone.saved.includes(phone.digits) ? qsTr("Remove number") : qsTr("Save number")
                }
            }
        }
    }
}
