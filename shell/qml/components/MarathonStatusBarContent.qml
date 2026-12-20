pragma ComponentBehavior: Bound
import QtQuick
import "../ui/PhosphorGlyphs.js" as Phosphor

// Shared Marathon status area. Each target supplies measured state and its
// own backdrop colours. An absent measurement never becomes a percentage.
Item {
    id: statusBar

    required property string timeString
    required property string iconFamily
    required property bool isPluggedIn
    required property bool isOnLockScreen
    required property bool isLocked
    required property bool isWifiOn
    required property bool wifiConnected
    property string unavailableBatteryLabel: ""
    property string wifiUnavailableLabel: ""
    property int batteryLevel: -1
    property int wifiStrength: -1
    property bool isAnimatingLock: false
    property string lockTransition: ""
    property bool isAirplaneMode: false
    property bool isDndMode: false
    property bool isBluetoothOn: false
    property bool isBluetoothConnected: false
    property bool modemAvailable: false
    property int cellularStrength: 0
    property string dataType: ""
    property bool ethernetConnected: false
    property Component activityChip: null

    // Colours and padding come from the target's theme: Silica and MColors
    // in the shell, the R1 Home on QNX.
    required property color leftColor
    required property color centerColor
    required property color rightColor
    property string fontFamily: Qt.application.font.family
    property int pageMargin: 18
    required property int padding
    property int iconSize: 24
    property int smallSize: 19
    property int extraSmallSize: 16
    property int tinySize: 14
    property int quickDuration: 0
    property int moderateDuration: 0
    readonly property alias leftGroup: leftIconGroup
    readonly property alias centerGroup: centerContent
    readonly property alias rightGroup: rightIconGroup
    readonly property alias clockLabel: clockText
    readonly property alias lockGlyph: lockIcon

    component StatusGlyph: Text {
        required property string name
        property int size: 24
        text: Phosphor.Glyphs[name] || ""
        font.family: statusBar.iconFamily
        font.pixelSize: size
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        Accessible.ignored: !Accessible.name
    }

    function batteryIcon(level, charging) {
        return charging ? "battery-charging" : level < 0 ? "battery-empty" : level <= 10 ? "battery-warning" : level <= 25 ? "battery-low" : level <= 50 ? "battery-medium" : "battery-full";
    }

    // Strength is carried by the glyph, never by opacity: dimmed icons fall
    // below 3:1 on the bar and the steps can't be told apart.
    function signalIcon(strength) {
        return strength === 0 ? "cell-signal-none" : strength <= 25 ? "cell-signal-low" : strength <= 50 ? "cell-signal-medium" : strength <= 75 ? "cell-signal-high" : "cell-signal-full";
    }

    function wifiIcon(enabled, strength, connected) {
        return !enabled || !connected ? "wifi-slash" : strength < 0 ? "wifi" : strength <= 33 ? "wifi-low" : strength <= 66 ? "wifi-medium" : "wifi-high";
    }

    Row {
        id: leftIconGroup

        anchors.left: parent.left
        anchors.leftMargin: statusBar.pageMargin
        anchors.verticalCenter: parent.verticalCenter
        spacing: statusBar.padding
        z: 1

        StatusGlyph {
            name: statusBar.batteryIcon(statusBar.batteryLevel, statusBar.isPluggedIn)
            Accessible.name: statusBar.isPluggedIn && statusBar.batteryLevel < 0 ? qsTr("External power connected") : statusBar.batteryLevel < 0 ? qsTr("Battery level unavailable") : qsTr("Battery %1%").arg(statusBar.batteryLevel)
            color: statusBar.leftColor
            size: statusBar.iconSize
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            visible: text.length > 0
            text: statusBar.batteryLevel >= 0 ? statusBar.batteryLevel + "%" : statusBar.unavailableBatteryLabel
            color: statusBar.leftColor
            font.family: statusBar.fontFamily
            font.pixelSize: statusBar.extraSmallSize
            font.features: ({
                    "tnum": 1
                })
            renderType: Text.QtRendering
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Loader {
        id: activityChipLoader
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        active: statusBar.activityChip !== null
        sourceComponent: statusBar.activityChip
        z: 2

        opacity: active ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: statusBar.quickDuration
                easing.type: Easing.OutCubic
            }
        }
    }

    Item {
        id: centerContent

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(clockText.implicitWidth, lockIcon.width)
        height: Math.max(clockText.implicitHeight, lockIcon.height)
        opacity: statusBar.activityChip !== null ? 0 : 1
        visible: opacity > 0.01
        Behavior on opacity {
            NumberAnimation {
                duration: statusBar.quickDuration
                easing.type: Easing.OutCubic
            }
        }

        Text {
            id: clockText

            anchors.centerIn: parent
            visible: opacity > 0.01
            opacity: statusBar.isOnLockScreen ? 0 : 1
            text: statusBar.timeString
            color: statusBar.centerColor
            font.family: statusBar.fontFamily
            font.pixelSize: statusBar.smallSize
            font.features: ({
                    "tnum": 1
                })
            renderType: Text.QtRendering

            Behavior on opacity {
                NumberAnimation {
                    duration: statusBar.quickDuration
                    easing.type: Easing.OutCubic
                }
            }
        }

        StatusGlyph {
            id: lockIcon
            Accessible.name: statusBar.isLocked ? qsTr("Locked") : qsTr("Unlocked")

            anchors.centerIn: parent
            // Hard visibility gate: an opacity-only gate left a faint
            // glyph behind the clock on the L5 panel.
            visible: statusBar.isOnLockScreen
            opacity: statusBar.isOnLockScreen ? 1 : 0
            name: statusBar.isLocked ? "lock" : "lock-open"
            size: statusBar.iconSize
            color: statusBar.centerColor
            scale: statusBar.isAnimatingLock ? 0.8 : 1
            rotation: {
                if (statusBar.lockTransition === "locking")
                    return 15;
                if (statusBar.lockTransition === "unlocking")
                    return -15;
                return 0;
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: statusBar.quickDuration
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on scale {
                NumberAnimation {
                    duration: statusBar.moderateDuration
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on rotation {
                NumberAnimation {
                    duration: statusBar.moderateDuration
                    easing.type: Easing.OutCubic
                }
            }
        }
    }

    Row {
        id: rightIconGroup

        anchors.right: parent.right
        anchors.rightMargin: statusBar.pageMargin
        anchors.verticalCenter: parent.verticalCenter
        spacing: statusBar.padding
        z: 1

        StatusGlyph {
            name: "plane"
            color: statusBar.rightColor
            size: statusBar.iconSize
            anchors.verticalCenter: parent.verticalCenter
            visible: statusBar.isAirplaneMode
        }

        StatusGlyph {
            name: "bell-slash"
            color: statusBar.rightColor
            size: statusBar.iconSize
            anchors.verticalCenter: parent.verticalCenter
            visible: statusBar.isDndMode
        }

        StatusGlyph {
            name: statusBar.isBluetoothConnected ? "bluetooth-connected" : "bluetooth"
            color: statusBar.rightColor
            size: statusBar.iconSize
            anchors.verticalCenter: parent.verticalCenter
            visible: statusBar.isBluetoothOn
        }

        StatusGlyph {
            name: statusBar.signalIcon(statusBar.cellularStrength)
            color: statusBar.rightColor
            size: statusBar.iconSize
            anchors.verticalCenter: parent.verticalCenter
            visible: statusBar.modemAvailable
        }

        Text {
            text: statusBar.dataType
            color: statusBar.rightColor
            font.family: statusBar.fontFamily
            font.pixelSize: statusBar.tinySize
            anchors.verticalCenter: parent.verticalCenter
            visible: statusBar.modemAvailable && statusBar.dataType !== "" && statusBar.dataType !== "Unknown"
        }

        StatusGlyph {
            name: "cable"
            color: statusBar.rightColor
            size: statusBar.iconSize
            anchors.verticalCenter: parent.verticalCenter
            visible: statusBar.ethernetConnected
        }

        StatusGlyph {
            Accessible.name: statusBar.wifiUnavailableLabel || (statusBar.wifiConnected ? qsTr("Wi-Fi connected") : qsTr("Wi-Fi disconnected"))
            name: statusBar.wifiUnavailableLabel ? "wifi-x" : statusBar.wifiIcon(statusBar.isWifiOn, statusBar.wifiStrength, statusBar.wifiConnected)
            color: statusBar.rightColor
            size: statusBar.iconSize
            anchors.verticalCenter: parent.verticalCenter
            visible: statusBar.isWifiOn || statusBar.wifiUnavailableLabel.length > 0
        }
    }
}
