import QtQuick
import QtTest
import App

TestCase {
    id: testCase

    name: "Main"
    when: windowShown

    Component {
        id: mainComponent

        Main {}
    }

    function test_buttons_add_a_box_and_undo_it() {
        const window = createTemporaryObject(mainComponent, testCase);
        verify(waitForRendering(window.contentItem));
        const model = (findChild(window, "viewport") as Viewport).document;
        compare(model.objectCount, 0);

        mouseClick(findChild(window, "addBoxButton"));
        compare(model.objectCount, 1);
        mouseClick(findChild(window, "undoButton"));
        compare(model.objectCount, 0);
    }

    function test_a_file_that_is_not_a_package_shows_an_error() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        model.addBox();
        model.open(Qt.resolvedUrl("tst_main.qml"));
        const dialog = findChild(window, "errorDialog");
        tryCompare(dialog, "opened", true);
        verify(dialog.message.includes("tst_main.qml"));
        // What was open is still there.
        compare(model.objectCount, 1);
        compare(model.loadingName, "");
    }

    function test_the_object_list_marks_faults_and_selects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        model.open(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        const list = findChild(window, "objectList");
        tryCompare(list, "count", 2);
        tryVerify(() => list.itemAtIndex(0)?.isFaulty ?? false);
        compare(list.itemAtIndex(0).detail, "Not closed: 1 hole");
        compare(list.itemAtIndex(1).isFaulty, false);

        const faults = findChild(window, "faultList");
        mouseClick(list.itemAtIndex(1));
        compare(model.selectedCount, 1);
        compare(faults.count, 0);
        mouseClick(list.itemAtIndex(0), 20, 10, Qt.LeftButton, Qt.ControlModifier);
        compare(model.selectedCount, 2);
        compare(faults.count, 1);
    }
}
