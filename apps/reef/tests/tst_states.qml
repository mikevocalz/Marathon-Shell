import QtQuick
import QtTest
import Sailfish.Silica 1.0
import Marathon.Silica 1.0
import Shipwright.Reef 1.0
import "../ui/pages"

TestCase {
    id: testCase

    name: "ReefStates"
    when: windowShown
    visible: true
    width: 540
    height: 1140

    Component {
        id: browseApp
        ApplicationWindow {
            width: 320
            height: 640
            initialPage: Component {
                BrowsePage {
                    title: "All apps"
                }
            }
        }
    }
    Component {
        id: licencesApp
        ApplicationWindow {
            width: 320
            height: 640
            initialPage: Component {
                LicencesPage {}
            }
        }
    }

    function init() {
        Reef.lastError = "";
        Reef.busy = false;
        Reef.refreshes = 0;
        Reef.browseModel.clear();
        Reef.licenceModel.clear();
    }

    function page(app) {
        tryVerify(() => app.pageStack.currentPage !== null);
        return app.pageStack.currentPage;
    }

    // A failed catalogue read is not an empty category.
    function test_browseSplitsLoadingFailureAndEmpty() {
        const p = page(createTemporaryObject(browseApp, testCase));
        const loading = findChild(p, "browseLoading");
        const error = findChild(p, "browseError");
        const empty = findChild(p, "browseEmpty");
        Reef.busy = true;
        verify(loading.running);
        verify(!error.enabled && !empty.enabled);
        Reef.busy = false;
        Reef.lastError = "network unreachable";
        verify(!loading.running);
        verify(error.enabled && !empty.enabled);
        compare(error.text, "Couldn't load the apps");
        compare(error.hintText, "Pull down to try again");
        error.retry();
        compare(Reef.refreshes, 1);
        Reef.lastError = "";
        verify(!error.enabled && empty.enabled);
        compare(empty.text, "Nothing here yet");
    }

    // "No licences" waits until Reef has finished reading them.
    function test_licencesLoadBeforeSayingNone() {
        const p = page(createTemporaryObject(licencesApp, testCase));
        const loading = findChild(p, "licencesLoading");
        const empty = findChild(p, "licencesEmpty");
        Reef.busy = true;
        verify(loading.running);
        compare(loading.text, "Loading licences");
        verify(!empty.enabled);
        Reef.busy = false;
        verify(!loading.running);
        verify(empty.enabled);
        compare(empty.text, "No licences");
    }
}
