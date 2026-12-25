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
}
