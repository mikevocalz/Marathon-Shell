import QtQuick
import Sailfish.Silica as S
import "Activation.js" as Activation

S.Button {
    id: root

    activeFocusOnTab: true
    // Keel draws the fill at opacityFaint, 1.7-2.1:1 against the page. The
    // edge at opacityLow passes the 3:1 control-boundary contrast.
    border.color: S.Theme.rgba(root.palette.primaryColor, S.Theme.opacityLow)
    border.highlightColor: S.Theme.highlightColor
    // A 44-unit touch area (ContentStyle.minimumTouchTarget, 88 px at
    // pixelRatio 1) around Keel's 35-unit button. Keel centres its
    // background in the height, so the visible button keeps its size.
    height: Math.max(implicitHeight, 88 * S.Theme.pixelRatio)
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: root.clicked(null)
    Keys.onPressed: function (event) {
        if (root.enabled && Activation.isActivationKey(event)) {
            event.accepted = true;
            root.clicked(null);
        }
    }

    FocusFrame {
        parent: root
        anchors.topMargin: root._keelVerticalMargin
        anchors.bottomMargin: root._keelVerticalMargin
    }
}
