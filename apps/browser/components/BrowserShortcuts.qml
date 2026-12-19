pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: keys
    required property var browser
    required property bool active
    required property bool composing
    signal editAddress
    signal dismiss
    readonly property bool available: active && !composing && !browser.editingAddress
    function cycle(step) {
        const count = browser.tabs.count;
        if (count < 2)
            return;
        const index = (browser.currentTabIndex + step + count) % count;
        browser.switchToTab(browser.tabs.get(index).tabId);
    }
    Shortcut {
        sequence: "Ctrl+L"
        enabled: keys.active && !keys.composing
        autoRepeat: false
        onActivated: keys.editAddress()
    }
    Shortcut {
        sequence: "Ctrl+T"
        enabled: keys.available
        autoRepeat: false
        onActivated: keys.browser.createNewTab()
    }
    Shortcut {
        sequence: "Ctrl+W"
        enabled: keys.available && !!keys.browser.currentTab
        autoRepeat: false
        onActivated: keys.browser.closeTab(keys.browser.currentTab.tabId)
    }
    Shortcut {
        sequence: "Ctrl+Shift+T"
        enabled: keys.available && !keys.browser.isPrivateMode && !!keys.browser.closedUrl
        autoRepeat: false
        onActivated: keys.browser.reopenTab()
    }
    Shortcut {
        sequence: "Ctrl+Tab"
        enabled: keys.available && keys.browser.tabs.count > 1
        onActivated: keys.cycle(1)
    }
    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        enabled: keys.available && keys.browser.tabs.count > 1
        onActivated: keys.cycle(-1)
    }
    Shortcut {
        sequence: "Escape"
        enabled: keys.active && !keys.composing && keys.browser.editingAddress
        autoRepeat: false
        onActivated: keys.dismiss()
    }
}
