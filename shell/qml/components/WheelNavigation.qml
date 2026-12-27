import QtQuick

// Choose one source per device. Screen size alone does not imply a wheel.
Item {
    id: wheel

    property bool activationEnabled: true
    property string inputMode: "keys"
    readonly property bool supported: inputMode === "keys" || inputMode === "angle" || inputMode === "screen"
    property real remainder: 0
    onInputModeChanged: remainder = 0
    onEnabledChanged: remainder = 0
    onVisibleChanged: remainder = 0
    Timer {
        id: expiry
        interval: 180
        onTriggered: wheel.remainder = 0
    }

    function turn(delta) {
        if (!enabled || !visible || !supported || inputMode === "keys" || !delta || !Number.isFinite(delta))
            return;
        if (delta * remainder < 0)
            remainder = 0;
        const units = inputMode === "screen" ? 10 : 120;
        const total = remainder + delta;
        remainder = total % units;
        expiry.restart();
        const steps = Math.min(8, Math.floor(Math.abs(total) / units));
        for (let i = 0; i < steps && enabled && visible; ++i)
            stepped(total > 0 ? -1 : 1);
    }

    WheelHandler {
        target: null
        enabled: wheel.enabled && wheel.supported && wheel.inputMode !== "keys"
        acceptedDevices: PointerDevice.Mouse
        acceptedModifiers: Qt.NoModifier
        onWheel: event => {
            event.accepted = event.angleDelta.y !== 0 && event.pixelDelta.y === 0;
            if (event.accepted)
                wheel.turn(event.angleDelta.y);
        }
    }

    signal stepped(int direction)
    signal activated

    Shortcut {
        enabled: wheel.enabled && wheel.visible && wheel.inputMode === "keys"
        autoRepeat: false
        sequence: "Up"
        onActivated: wheel.stepped(-1)
    }
    Shortcut {
        enabled: wheel.enabled && wheel.visible && wheel.inputMode === "keys"
        autoRepeat: false
        sequence: "Down"
        onActivated: wheel.stepped(1)
    }
    Shortcut {
        enabled: wheel.enabled && wheel.visible && wheel.supported && wheel.activationEnabled
        sequences: ["Return", "Enter"]
        autoRepeat: false
        onActivated: wheel.activated()
    }
}
