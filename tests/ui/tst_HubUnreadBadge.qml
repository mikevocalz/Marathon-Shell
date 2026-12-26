import QtQuick
import QtTest
import MarathonOS.Shell 1.0

TestCase {
    name: "HubUnreadBadge"
    when: windowShown
    visible: true
    width: 480
    height: 640

    MUnreadBadge {
        id: badge
        count: 0
    }

    function test_countChanges() {
        verify(!badge.visible);
        badge.count = 1;
        verify(badge.visible);
        compare(badge.displayCount, "1");
        verify(badge.width >= badge.height);
        badge.count = 99;
        compare(badge.displayCount, "99");
        badge.count = 147;
        compare(badge.displayCount, "99+");
        compare(badge.count, 147);
        verify(badge.width > badge.height);
        badge.count = 0;
        verify(!badge.visible);
    }
}
