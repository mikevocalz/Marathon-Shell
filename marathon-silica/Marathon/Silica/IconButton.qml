import QtQuick
import Sailfish.Silica as S
import "Activation.js" as Activation

S.IconButton {
    id: root

    activeFocusOnTab: true
    // Keel's 40-unit square grows to the 44-unit touch area
    // (ContentStyle.minimumTouchTarget); the icon stays centred at its size.
    width: Math.max(S.Theme.itemSizeSmall, 88 * S.Theme.pixelRatio)
    height: Math.max(S.Theme.itemSizeSmall, 88 * S.Theme.pixelRatio)
    Accessible.role: Accessible.Button
    Accessible.name: Activation.iconName(icon.source)
    Accessible.onPressAction: root.clicked(null)
    Keys.onPressed: function (event) {
        if (root.enabled && Activation.isActivationKey(event)) {
            event.accepted = true;
            root.clicked(null);
        }
    }

    FocusFrame {
        parent: root
    }
}
