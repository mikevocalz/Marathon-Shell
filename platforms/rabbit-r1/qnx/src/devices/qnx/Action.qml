import QtQuick

Rectangle {
    id: button
    property bool flat: false
    property string label
    property bool primary: false
    // A toggle reports its state to assistive technology. Its visible state
    // is `primary`, which callers bind to the same condition.
    property bool checkable: false
    property bool checked: false
    signal clicked
    implicitHeight: R1Theme.constants.touchTargetMinimum
    implicitWidth: Math.max(R1Theme.constants.touchTargetMinimum, caption.implicitWidth + 2 * R1Theme.spacing.md)
    radius: R1Theme.radius.xl
    color: flat ? (activeFocus ? R1Theme.colors.tealHalo : "transparent") : tap.pressed ? R1Theme.colors.marathonTealBright : primary ? R1Theme.colors.accent : R1Theme.elevation.getSurface(4)
    // The edge keeps the button's bounds at 3:1 or better on every R1
    // surface. Focus widens it to the accent ring the Home grid uses, or to
    // the on-accent colour where the button itself is filled with accent.
    border.color: activeFocus ? (primary || tap.pressed ? R1Theme.colors.textOnAccent : R1Theme.colors.accent) : primary || tap.pressed ? "transparent" : R1Theme.colors.onContent(0.4)
    border.width: flat ? 0 : activeFocus ? R1Theme.u(2) : 1
    activeFocusOnTab: visible && enabled
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.checkable: checkable
    Accessible.checked: checked
    Accessible.onPressAction: if (enabled && visible)
        clicked()
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()
    Text {
        id: caption
        anchors.centerIn: parent
        width: Math.min(implicitWidth, button.width - 2 * R1Theme.spacing.sm)
        horizontalAlignment: Text.AlignHCenter
        text: button.label
        font.family: button.flat ? R1Theme.typography.bodyFace : R1Theme.typography.fontFamily
        color: !button.flat && (button.primary || tap.pressed) ? R1Theme.colors.textOnAccent : R1Theme.colors.textPrimary
        font.pixelSize: R1Theme.typography.sizeHeadline
        font.weight: Font.DemiBold
        // A long label shrinks toward the footnote size before it clips.
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: R1Theme.typography.sizeFootnote
        elide: Text.ElideRight
    }
    property bool useTapHandler: true
    TapHandler {
        id: tap
        enabled: button.useTapHandler
        gesturePolicy: TapHandler.WithinBounds
        onTapped: button.clicked()
    }
}
