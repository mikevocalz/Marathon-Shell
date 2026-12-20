import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0

TestCase {
    id: testCase

    name: "States"
    when: windowShown
    visible: true
    width: 540
    height: 960

    SignalSpy {
        id: spy
    }

    Component {
        id: window

        ApplicationWindow {
            width: 540
            height: 960
            initialPage: Component {
                Page {
                    SilicaListView {
                        objectName: "list"
                        anchors.fill: parent
                        model: 0

                        EmptyState {
                            enabled: true
                            text: "No notes"
                            hintText: "Pull down to write one"
                        }
                        ErrorState {
                            enabled: true
                            text: "Couldn't load your notes"
                            hintText: "Nothing was deleted"
                        }
                        PermissionState {
                            enabled: true
                            text: "Notes can't see your files"
                        }
                        LoadingState {
                            running: true
                            text: "Loading notes"
                        }
                    }
                }
            }
        }
    }

    function states() {
        const w = createTemporaryObject(window, testCase);
        let list = null;
        tryVerify(() => (list = findChild(w, "list")) !== null);
        return {
            empty: findChild(list, "emptyState"),
            error: findChild(list, "errorState"),
            permission: findChild(list, "permissionState"),
            loading: findChild(list, "loadingState")
        };
    }

    // Keel's own hint is 3.2:1; the shared states use secondaryHighlightColor.
    function test_hintUsesReadableRole() {
        const s = states();
        compare(s.empty._hintLabel.color, s.empty.palette.secondaryHighlightColor);
        compare(s.empty._hintLabel.opacity, 1.0);
        compare(s.empty.Accessible.name, "No notes");
        compare(s.empty.Accessible.description, "Pull down to write one");
    }

    // "Nothing here" has no action; "couldn't load" offers one.
    function test_emptyHasNoAction() {
        verify(!states().empty.actionButton.visible);
    }

    function test_errorRetries() {
        const s = states();
        const action = s.error.actionButton;
        verify(action.visible);
        compare(action.text, "Try again");
        verify(action.height >= 88 * Theme.pixelRatio);
        spy.target = s.error;
        spy.signalName = "retry";
        spy.clear();
        // The states share one centre line here, so press the button itself.
        action.clicked(null);
        compare(spy.count, 1);
        verify(s.error.height >= action.y + action.height);
    }

    function test_permissionRequestsAccess() {
        const s = states();
        compare(s.permission.actionButton.text, "Allow access");
        spy.target = s.permission;
        spy.signalName = "requestAccess";
        spy.clear();
        s.permission.actionButton.clicked(null);
        compare(spy.count, 1);
    }

    function test_loadingAnnouncesOnlyWhileRunning() {
        const s = states();
        compare(s.loading.Accessible.name, "Loading notes");
        verify(!s.loading.Accessible.ignored);
        s.loading.running = false;
        verify(s.loading.Accessible.ignored);
    }
}
