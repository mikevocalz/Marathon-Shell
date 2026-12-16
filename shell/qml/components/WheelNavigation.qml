import QtQuick

// Hall wheel events arrive as arrow keys. Keep power assigned to the OS.
Item {
    id: wheel

    signal stepped(int direction)
    signal activated

    Shortcut {
        enabled: wheel.enabled
        sequence: "Up"
        onActivated: wheel.stepped(-1)
    }
    Shortcut {
        enabled: wheel.enabled
        sequence: "Down"
        onActivated: wheel.stepped(1)
    }
    Shortcut {
        enabled: wheel.enabled
        sequences: ["Return", "Enter"]
        autoRepeat: false
        onActivated: wheel.activated()
    }
}
