import QtQuick
import QtTest
import "../../shell/qml"

TestCase {
    name: "DuoToolsTest"
    when: windowShown
    visible: true
    width: 390
    height: 844

    DuoTools {
        id: tools
        anchors.fill: parent
    }

    function test_controls() {
        mouseClick(tools, 195, 25);
        compare(tools.page, 1);
        mouseClick(tools, 325, 25);
        compare(tools.page, 2);
        mouseClick(tools, 130, 490);
        verify(tools.started > 0);
        tools.visible = false;
        wait(1100);
        tools.visible = true;
        tryVerify(() => tools.seconds >= 1);
        mouseClick(tools, 260, 490);
        compare(tools.seconds, 0);
        compare(tools.started, 0);
        mouseClick(tools, 65, 25);
        compare(tools.page, 0);
    }

    function test_hiddenNoteRejectsKeys() {
        const note = findChild(tools, "duoNote");
        verify(note);
        mouseClick(tools, 195, 25);
        mouseClick(tools, 80, 150);
        tryVerify(() => note.activeFocus);
        keyClick(Qt.Key_A);
        compare(note.text, "a");
        for (const x of [65, 325]) {
            mouseClick(tools, x, 25);
            keyClick(Qt.Key_B);
            compare(note.text, "a");
            verify(!note.activeFocus);
            mouseClick(tools, 195, 25);
            mouseClick(tools, 80, 150);
            tryVerify(() => note.activeFocus);
        }
        mouseClick(tools, 65, 25);
    }
}
