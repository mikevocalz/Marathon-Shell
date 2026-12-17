import MarathonOS.Shell 1.0
import QtQuick
import Sailfish.Silica 1.0 as Silica

// The status area: battery left, clock (or lock glyph) centre,
// radios right. No background; small regular-weight text.
MarathonStatusBarContent {
    id: statusBar

    height: Constants.statusBarHeight
    iconFamily: MTypography.iconFontThin
    fontFamily: Silica.Theme.fontFamily
    pageMargin: Silica.Theme.horizontalPageMargin
    padding: Silica.Theme.paddingSmall
    iconSize: Silica.Theme.iconSizeExtraSmall
    smallSize: Silica.Theme.fontSizeSmall
    extraSmallSize: Silica.Theme.fontSizeExtraSmall
    tinySize: Silica.Theme.fontSizeTiny
    quickDuration: MMotion.quick
    moderateDuration: MMotion.moderate
    leftColor: leftTone.glyph
    centerColor: centerTone.glyph
    rightColor: rightTone.glyph

    timeString: SystemStatusStore.timeString
    batteryLevel: SystemStatusStore.batteryLevel
    isPluggedIn: SystemStatusStore.isPluggedIn
    isWifiOn: SystemStatusStore.isWifiOn
    wifiStrength: SystemStatusStore.wifiStrength
    isAirplaneMode: SystemStatusStore.isAirplaneMode
    isDndMode: SystemStatusStore.isDndMode
    isBluetoothOn: SystemStatusStore.isBluetoothOn
    isBluetoothConnected: SystemStatusStore.isBluetoothConnected
    cellularStrength: SystemStatusStore.cellularStrength
    dataType: SystemStatusStore.dataType
    ethernetConnected: SystemStatusStore.ethernetConnected
    modemAvailable: Modem.modemAvailable
    wifiConnected: Network.wifiConnected
    isOnLockScreen: SessionStore.isOnLockScreen
    isLocked: SessionStore.isLocked
    isAnimatingLock: SessionStore.isAnimatingLock
    lockTransition: SessionStore.lockTransition

    // Each cluster's glyphs go dark over a light backdrop, light over a dark one.
    component Tone: BackdropProbe {
        property color glyph: light ? Silica.Theme.darkPrimaryColor : Silica.Theme.lightPrimaryColor

        height: parent.height
        fallbackLight: Silica.Theme.colorScheme === Silica.Theme.DarkOnLight

        Behavior on glyph {
            ColorAnimation {
                duration: MMotion.durationFor("hover")
                easing.type: MMotion.easingFor("hover")
            }
        }
    }

    Tone {
        id: leftTone

        x: statusBar.leftGroup.x
        width: statusBar.leftGroup.width
    }

    Tone {
        id: centerTone

        x: statusBar.centerGroup.x
        width: statusBar.centerGroup.width
    }

    Tone {
        id: rightTone

        x: statusBar.rightGroup.x
        width: statusBar.rightGroup.width
    }
}
