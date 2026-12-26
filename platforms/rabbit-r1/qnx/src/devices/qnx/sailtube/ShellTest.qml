import QtQuick

/** What the shell does around SailTube, with FakeApp.h in place of the app. */
Item {
    id: test
    property var root
    property var view
    property var keyboard
    property var autoLock
    function start(shell, loader, keys, lock) {
        root = shell;
        view = loader;
        keyboard = keys;
        autoLock = lock;
        root.locked = false;
        root.open("SailTube");
        run.start();
    }
    TextInput {
        id: field
        visible: false
    }
    Timer {
        id: run
        interval: 60
        onTriggered: {
            try {
                test.check();
                console.log("PASS SailTube tile, input, wake, keyboard and background");
                Qt.exit(0);
            } catch (e) {
                console.error("SailTube shell test:", e.message);
                Qt.exit(4);
            }
        }
    }
    function expect(actual, wanted, what) {
        if (String(actual) !== String(wanted))
            throw Error(what + ": " + actual + ", not " + wanted);
    }
    function check() {
        const app = view.item.app;
        expect(!!app && root.apps.includes("SailTube"), true, "started from its tile");
        expect(root.contentItem.width, view.item.width, "uses the full width");
        board.checkFrame(root);

        // The wheel follows the direction setting, and a press is the action.
        const forward = root.reverse ? -1 : 1;
        root.dial(forward);
        root.dial(-2 * forward);
        root.dial(0);
        expect(app.log, "wheel 1,wheel -2,action 0", "input");
        app.log = [];

        // A moving picture holds the lock timer and the panel's own dimmer.
        expect(autoLock.running, true, "locks when idle");
        app.pretend(true, null);
        expect([root.watchingVideo, autoLock.running, root.effectiveDelay], "true,false,4", "awake");
        app.pretend(false, null);
        expect([root.watchingVideo, autoLock.running, root.effectiveDelay], "false,true,0", "idle again");

        // The shell's keyboard types into the app's field, and turns no wheel into it.
        app.pretend(false, field);
        expect(keyboard.visible, true, "keyboard");
        keyboard.press("p");
        expect(field.text, "p", "typed");
        app.pretend(false, null);
        expect(keyboard.visible, false, "keyboard gone");

        // Leaving and locking hide the app, and it is the same app afterwards.
        app.pretend(true, null);
        root.goHome();
        expect([app.log, root.watchingVideo, autoLock.running], "hidden,false,true", "home");
        root.open("SailTube");
        expect(view.item.app === app, true, "same app");
        root.locked = true;
        root.locked = false;
        expect(app.log, "hidden,front,hidden,front", "lock");
        // An alarm takes the screen and the speaker.
        root.alertShown = true;
        expect(app.log[4], "hidden", "alarm");
        root.alertShown = false;

        // Closing the tile ends the app.
        root.goHome();
        root.dismiss("SailTube");
        expect(view.item, null, "closed");
    }
}
