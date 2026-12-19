import QtQuick
import Sailfish.Silica as S

// Shared body of EmptyState, ErrorState and PermissionState: Silica's
// ViewPlaceholder with a readable hint and an optional action button.
// Keel draws the hint in highlightColor at opacityLow, which measured 3.2:1
// on the captured ambiences; secondaryHighlightColor keeps it one step below
// the title and above 4.5:1.
S.ViewPlaceholder {
    id: root

    // The action is shown only when it has a label.
    property string actionText
    signal actionTriggered

    readonly property Item actionButton: action

    _hintLabel.color: root.palette.secondaryHighlightColor
    _hintLabel.opacity: 1.0
    height: _mainLabel.height + (hintText.length > 0 ? _hintLabel.height : 0) + (action.visible ? S.Theme.paddingLarge + action.height : 0)

    Accessible.role: Accessible.StaticText
    Accessible.name: text
    Accessible.description: hintText
    Accessible.ignored: !enabled

    Button {
        id: action

        objectName: "stateAction"
        anchors {
            top: root.hintText.length > 0 ? root._hintLabel.bottom : root._mainLabel.bottom
            topMargin: S.Theme.paddingLarge
            horizontalCenter: parent.horizontalCenter
        }
        visible: root.actionText.length > 0
        text: root.actionText
        onClicked: root.actionTriggered()
    }
}
