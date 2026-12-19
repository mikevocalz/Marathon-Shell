import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Shipwright.Pilot 1.0
import "../ui/pages"

TestCase {
    id: testCase

    name: "PilotTriage"
    when: windowShown
    visible: true
    width: 540
    height: 1140

    Component {
        id: appComponent
        ApplicationWindow {
            width: 540
            height: 1140
            initialPage: Component {
                TriagePage {}
            }
        }
    }

    function init() {
        Pilot.reset();
    }

    function makePage() {
        const app = createTemporaryObject(appComponent, testCase);
        tryVerify(() => app.pageStack.currentPage !== null && !app.pageStack.busy);
        return app.pageStack.currentPage;
    }

    // pilotd not answering is not "No events".
    function test_failureIsNotAnEmptyList() {
        Pilot.triageAnswer = {
            error: "Pilot is not available"
        };
        const page = makePage();
        const error = findChild(page, "triageError");
        verify(error.enabled);
        verify(!findChild(page, "triageEmpty").enabled);
        compare(error.text, "Couldn't load Pilot events. Pull down to try again.");
        Pilot.triageAnswer = [];
        error.retry();
        verify(!error.enabled);
        verify(findChild(page, "triageEmpty").enabled);
    }
}
