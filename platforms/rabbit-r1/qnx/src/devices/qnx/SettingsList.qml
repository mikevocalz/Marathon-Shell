import QtQuick

ShellList {
    id: menu
    required property var shell
    required property var panel
    model: [
        {
            icon: "wifi-high",
            title: qsTr("Wi-Fi"),
            info: shell.wifiLabel,
            run: () => panel.networks = true
        },
        {
            icon: "phone",
            title: qsTr("Phone"),
            info: shell.voiceLabel,
            run: () => shell.open("Phone")
        },
        {
            icon: "speaker-high",
            title: qsTr("Sound"),
            info: shell.volume ? qsTr("%1%").arg(shell.volume) : qsTr("Muted"),
            run: () => shell.showQuick()
        },
        {
            icon: "clock",
            title: qsTr("Date and time"),
            info: shell.clockSet ? shell.timeText : qsTr("Set the time"),
            run: () => shell.open("Clock")
        },
        {
            icon: "timer",
            title: qsTr("Clock format"),
            info: shell.twelveHour ? qsTr("12 hour") : qsTr("24 hour"),
            run: () => shell.commit({
                    format: shell.twelveHour ? "24h" : "12h"
                })
        },
        {
            icon: "swap",
            title: qsTr("Reverse wheel"),
            info: shell.reverse ? qsTr("On") : qsTr("Off"),
            run: () => {
                if (shell.commit({
                    reverse: !shell.reverse
                }))
                    shell.reverse = shell.dataStore.reverse;
            }
        },
        {
            icon: "lock",
            title: qsTr("Lock after"),
            info: [qsTr("1 minute"), qsTr("15 seconds"), qsTr("30 seconds"), qsTr("2 minutes"), qsTr("Never")][shell.delayIndex],
            run: () => {
                if (shell.commit({
                    delayIndex: (shell.delayIndex + 1) % 5
                }))
                    shell.delayIndex = shell.dataStore.delayIndex;
            }
        },
        {
            icon: "sliders",
            title: qsTr("Side button and dock"),
            info: qsTr("Double and triple click"),
            run: () => panel.controls = true
        },
        {
            icon: "gear",
            title: qsTr("Device status"),
            info: shell.persistentStorage ? qsTr("Saved on this device") : qsTr("Data clears on restart"),
            run: () => panel.statusOpen = true
        },
        {
            icon: "lock",
            title: qsTr("Lock now"),
            info: qsTr("Lock screen"),
            run: () => shell.locked = true
        },
        {
            icon: "power",
            title: qsTr("Power"),
            info: shell.batteryMv ? qsTr("%1 mV").arg(shell.batteryMv) : qsTr("Power options"),
            run: () => shell.showPower = true
        }
    ]
    onChosen: entry => {
        if (!shell.locked && !shell.quickOpen && !shell.alertShown && !(shell.powerState & 15))
            entry.run();
    }
}
