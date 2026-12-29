import QtQuick
import QtTest
import App

// Several documents, each in its own window.
TestCase {
    id: testCase

    // Those that a test made with Windows.open(). They are gone at its end.
    property list<Main> opened

    name: "Windows"
    when: windowShown

    Component {
        id: mainComponent

        Main {}
    }

    // The first window of the app.
    function start(): Main {
        const window = createTemporaryObject(mainComponent, testCase) as Main;
        compare(Windows.current, window);
        return window;
    }

    // What `action` opened.
    function openedBy(action: var): Main {
        const before = Windows.current;
        action();
        verify(Windows.current !== before);
        const window = Windows.current as Main;
        opened.push(window);
        return window;
    }

    function modelOf(window: Main): DocumentModel {
        return (findChild(window, "viewport") as Viewport).document;
    }

    function trigger(window: Main, id: string) {
        window.windowActions[id].trigger();
    }

    function cleanup() {
        Windows.stay();
        for (const window of opened) {
            if (window) {
                window.mayClose = true;
                window.close();
            }
        }
        opened = [];
        wait(0);
        testFiles.emptyClipboard();
    }

    function test_each_window_has_its_own_document() {
        const first = start();
        modelOf(first).addBox();
        const second = openedBy(() => trigger(first, "file.new_window"));
        verify(second.visible);
        compare(modelOf(second).objectCount, 0);
        modelOf(second).addBox();
        modelOf(second).addBox();
        compare(modelOf(first).objectCount, 1);
        modelOf(second).undo();
        compare(modelOf(second).objectCount, 1);
        compare(modelOf(first).objectCount, 1);
    }

    function test_objects_are_copied_from_one_window_to_another() {
        const first = start();
        const source = modelOf(first);
        source.open(Qt.resolvedUrl("../data/two_plates.3mf"));
        tryVerify(() => source.objectCount > 0);
        const second = openedBy(() => trigger(first, "file.new_window"));
        const target = modelOf(second);
        verify(!target.canPaste);
        source.selectAll();
        source.copySelection();
        verify(target.canPaste);
        target.paste();
        compare(target.objectCount, source.objectCount);
        // It doesn't need the other window any more.
        const file = testFiles.url("pasted.3mf");
        first.mayClose = true;
        first.close();
        target.saveAs(file);
        const question = findChild(second, "saveNotesDialog") as SaveNotesDialog;
        tryCompare(question, "opened", true);  // It has filaments, but isn't a Bambu project.
        question.accept();
        tryVerify(() => !target.hasChanges);
        const count = target.objectCount;
        target.open(file);
        tryCompare(target, "loadingName", "");
        compare(target.objectCount, count);
    }

    function test_a_file_is_open_only_once() {
        const file = Qt.resolvedUrl("../data/two_plates.3mf");
        const first = start();
        modelOf(first).open(file);
        const second = openedBy(() => trigger(first, "file.new_window"));
        tryCompare(modelOf(first), "loadingName", "");
        second.openHereOrElsewhere(file);
        second.openInNewWindows([file]);
        second.openAfterAsking(file);
        wait(0);
        compare(modelOf(second).objectCount, 0);
        compare(modelOf(second).loadingName, "");
        // An empty window takes another file, and one with a document doesn't.
        const other = testFiles.url("other.3mf");
        testFiles.replace(other, file);
        second.openHereOrElsewhere(other);
        tryVerify(() => modelOf(second).objectCount > 0);
        const third = testFiles.url("third.3mf");
        testFiles.replace(third, file);
        const window = openedBy(() => second.openHereOrElsewhere(third));
        tryCompare(modelOf(window), "loadingName", "");
        compare(modelOf(window).fileUrl, third);
        compare(modelOf(second).fileUrl, other);
    }

    function test_a_file_of_another_format_is_open_only_once_too() {
        const file = Qt.resolvedUrl("../data/box.stl");
        const first = start();
        const second = openedBy(() => trigger(first, "file.new_window"));
        modelOf(first).open(file);
        // Also while it is being read, and while its unit is asked for.
        for (let i = 0; i < 2; ++i) {
            second.openHereOrElsewhere(file);
            second.openInNewWindows([file]);
            second.openAfterAsking(file);
            compare(modelOf(second).loadingName, "");
            tryCompare(modelOf(first), "loadingName", "");
        }
        findChild(first, "unitDialog")?.accept();
        tryVerify(() => modelOf(first).objectCount === 1);
        verify(Windows.show(file));
        // Its own window can open it again.
        verify(!Windows.show(file, first));
        compare(modelOf(second).objectCount, 0);
    }

    function test_dropped_files_can_get_a_window() {
        const first = start();
        modelOf(first).addBox();
        const dialog = findChild(first, "addDialog") as AddDialog;
        first.bring([Qt.resolvedUrl("../data/two_plates.3mf")], Qt.point(0, 0));
        tryCompare(dialog, "opened", true);
        const second = openedBy(() => mouseClick(findChild(dialog.footer, "newWindowButton")));
        tryVerify(() => modelOf(second).plateCount === 2);
        compare(modelOf(first).objectCount, 1);
        verify(!dialog.visible);
    }

    function test_quitting_asks_in_every_window_with_changes() {
        const first = start();
        modelOf(first).addBox();
        const second = openedBy(() => trigger(first, "file.new_window"));
        modelOf(second).addBox();
        const third = openedBy(() => trigger(first, "file.new_window"));
        trigger(first, "file.quit");
        // One has nothing to lose.
        tryVerify(() => !third?.visible);
        const dialogOf = window => findChild(window, "changesDialog");
        tryCompare(dialogOf(second), "opened", true);
        verify(!dialogOf(first).visible);
        // Canceling keeps the rest, also when that window is closed later.
        dialogOf(second).reject();
        tryCompare(dialogOf(second), "visible", false);
        verify(second.visible);
        second.mayClose = true;
        second.close();
        wait(50);
        verify(first.visible);
        verify(!dialogOf(first).visible);
        // The last one asks as before.
        trigger(first, "file.quit");
        tryCompare(dialogOf(first), "opened", true);
        dialogOf(first).discarded();
        tryCompare(first, "visible", false);
    }

    function test_unsaved_work_of_several_windows_comes_back() {
        const files = ["one.3mf", "two.3mf"];
        for (const name of files)
            testFiles.leaveUnsaved(testFiles.url(name), Qt.resolvedUrl("../data/two_plates.3mf"));
        const first = start();
        const dialog = findChild(first, "recoverDialog") as RecoverDialog;
        tryCompare(dialog, "opened", true);
        compare(dialog.copies.length, 2);
        const ids = dialog.copies.map(copy => copy.id);
        dialog.recoverChosen(ids[0]);
        dialog.forget(ids[0]);
        verify(dialog.visible);
        const second = openedBy(() => dialog.recoverChosen(ids[1]));
        dialog.forget(ids[1]);
        tryCompare(dialog, "visible", false);
        verify(!findChild(second, "recoverDialog").visible);
        tryCompare(modelOf(first), "plateCount", 2);
        tryCompare(modelOf(second), "plateCount", 2);
        verify(modelOf(first).hasChanges && modelOf(second).hasChanges);
        verify(modelOf(first).fileUrl !== modelOf(second).fileUrl);
        testFiles.stopRecovery();
    }
}
