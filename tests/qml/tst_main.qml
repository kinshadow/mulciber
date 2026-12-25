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
        const dialog = findChild(window, "messageDialog");
        tryCompare(dialog, "opened", true);
        verify(dialog.message.includes("tst_main.qml"));
        // What was open is still there.
        compare(model.objectCount, 1);
        compare(model.loadingName, "");
    }

    // A box in text, 0.02 units large, so probably meters.
    function smallStl(): string {
        const corners = [0, 1, 2, 3].map(i => (i === 1 ? 0.02 : 0) + " " + (i === 2 ? 0.02 : 0) + " " + (i === 3 ? 0.02 : 0));
        const facets = [[0, 2, 1], [0, 1, 3], [1, 2, 3], [2, 0, 3]];
        return "solid a\n" + facets.map(facet => "facet normal 0 0 0 outer loop " + facet.map(i => "vertex " + corners[i]).join(" ") + " endloop endfacet\n").join("") + "endsolid a\n";
    }

    function test_an_stl_file_is_imported_after_asking_for_its_unit() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const file = testFiles.url("klein é.stl");
        testFiles.write(file, smallStl());
        verify(model.canOpen(file));
        verify(!model.canOpen(testFiles.url("notes.txt")));
        verify(model.nameFilters[0].includes("*.stl"));
        watch(model);

        const dialog = findChild(window, "unitDialog");
        model.open(file);
        tryCompare(dialog, "opened", true);
        compare(model.objectCount, 0);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(model.objectCount, 0);

        model.open(file);
        tryCompare(dialog, "opened", true);
        compare(findChild(dialog, "unitBox").currentText, "Meters");
        verify(findChild(dialog, "unitResult").text.includes("20 mm"));
        dialog.accept();
        compare(model.objectCount, 1);
        compare(model.triangleCount, 4);
        // It is saved to a new file, never to the STL file.
        compare(model.fileName, "");
        compare(model.displayName, "klein é.stl");
        verify(window.title.startsWith("klein é.stl"));
        verify(!model.hasChanges);
        compare(model.suggestedUrl, testFiles.url("klein é.3mf"));
        model.saveAs(model.suggestedUrl);
        tryCompare(savedSpy, "count", 1);
        compare(model.fileName, "klein é.3mf");
    }

    function test_a_file_from_the_file_manager_is_opened_after_asking() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        testFiles.openFromSystem(Qt.resolvedUrl("../data/crossing.3mf"));
        tryVerify(() => model.fileName === "crossing.3mf");
        verify(findChild(window, "statusText").text.includes("Plate: 256 × 256 mm"));
        model.addBox();
        testFiles.openFromSystem(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        const dialog = findChild(window, "changesDialog");
        tryCompare(dialog, "opened", true);
        dialog.discarded();
        tryVerify(() => model.fileName === "painted_and_open.3mf");
    }

    function test_says_what_dropping_will_do() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const area = findChild(window, "dropArea");
        const project = Qt.resolvedUrl("../data/crossing.3mf");
        const notes = testFiles.url("notes.txt");
        area.offer([notes]);
        verify(area.description.includes("can't open"));
        area.offer([notes, testFiles.url("klein é.stl")]);
        compare(area.description, "Open “klein é.stl”");

        verify(!area.finish([notes]));
        const message = findChild(window, "messageDialog");
        tryCompare(message, "opened", true);
        message.close();
        verify(area.finish([project]));
        tryVerify(() => model.objectCount > 0);
        area.offer([project, project]);
        verify(area.description.includes("in place of"));
        verify(area.description.includes("one file"));
    }

    function test_objects_can_be_selected_with_the_keyboard() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        model.addBox();
        model.addBox();
        model.clearSelection();
        const list = findChild(window, "objectList");
        // Rows exist only once they are drawn.
        tryVerify(() => list.itemAtIndex(1) !== null);
        window.requestActivate();
        // An active window gets the keyboard a little later.
        tryVerify(() => window.activeFocusItem !== null);
        const hasMark = i => findChild(list.itemAtIndex(i), "keyboardMark").visible;
        mouseClick(list.itemAtIndex(0));
        compare(model.selectedCount, 1);
        verify(hasMark(0));
        keyClick(Qt.Key_Down);
        verify(hasMark(1));
        verify(!hasMark(0));
        compare(list.currentIndex, 1);
        verify(list.itemAtIndex(1).activeFocus);
        keyClick(Qt.Key_Space, Qt.ControlModifier);
        compare(model.selectedCount, 2);
        keyClick(Qt.Key_Space);
        compare(model.selectedCount, 1);
        verify(list.itemAtIndex(1).selected);
    }

    function test_the_toolbar_changes_the_view_style() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        mouseClick(findChild(window, "viewStyleButton"));
        const menu = findChild(window, "styleMenu");
        tryCompare(menu, "opened", true);
        mouseClick(menu.itemAt(2));
        compare(UserSettings.viewStyle, 2);
        UserSettings.viewStyle = 0;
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

    SignalSpy {
        id: savedSpy

        signalName: "saved"
    }

    SignalSpy {
        id: saveFailedSpy

        signalName: "saveFailed"
    }

    function watch(model) {
        for (const spy of [savedSpy, saveFailedSpy]) {
            spy.target = model;
            spy.clear();
        }
    }

    function test_a_new_document_can_be_saved_changed_and_opened_again() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const file = testFiles.url("模型 é #1.3mf");
        watch(model);
        model.addBox();
        verify(window.title.includes("*"));
        model.saveAs(file);
        tryCompare(savedSpy, "count", 1);
        compare(model.fileName, "模型 é #1.3mf");
        compare(model.fileUrl, file);
        verify(!model.hasChanges);
        verify(!window.title.includes("*"));

        model.addBox();
        verify(model.hasChanges);
        model.undo();
        verify(!model.hasChanges);
        model.redo();
        model.save();
        tryCompare(savedSpy, "count", 2);

        model.clear();
        compare(model.objectCount, 0);
        compare(model.fileName, "");
        model.open(file);
        tryCompare(model, "objectCount", 2);
        model.addBox();
        verify(model.canSave);
    }

    function test_another_programs_file_is_saved_as_an_exact_copy_or_not_at_all() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const original = Qt.resolvedUrl("../data/painted_and_open.3mf");
        const copy = testFiles.url("copy.3mf");
        watch(model);
        model.open(original);
        tryCompare(model, "objectCount", 2);
        model.saveAs(copy);
        tryCompare(savedSpy, "count", 1);
        verify(testFiles.read(original).byteLength > 0);
        verify(Qt.btoa(testFiles.read(copy)) === Qt.btoa(testFiles.read(original)));

        model.addBox();
        verify(!model.canSave);
        model.save();
        compare(saveFailedSpy.count, 1);
        tryCompare(findChild(window, "messageDialog"), "opened", true);
        verify(Qt.btoa(testFiles.read(copy)) === Qt.btoa(testFiles.read(original)));
    }

    function test_does_not_replace_a_file_that_another_program_changed() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const file = testFiles.url("changed.3mf");
        watch(model);
        model.addBox();
        model.saveAs(file);
        tryCompare(savedSpy, "count", 1);
        testFiles.write(file, "from another program");
        model.addBox();
        model.save();
        compare(saveFailedSpy.count, 1);
        compare(String(testFiles.read(file)), "from another program");
        verify(model.hasChanges);
    }

    function test_asks_before_changes_are_lost() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const dialog = findChild(window, "changesDialog");
        const file = testFiles.url("asked.3mf");
        watch(model);
        model.addBox();
        model.saveAs(file);
        tryCompare(savedSpy, "count", 1);
        model.addBox();

        window.close();
        tryCompare(dialog, "opened", true);
        verify(window.visible);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        verify(window.visible);
        verify(model.hasChanges);

        // Saves first, and then closes.
        window.close();
        tryCompare(dialog, "opened", true);
        dialog.accept();
        tryCompare(window, "visible", false);
        compare(savedSpy.count, 2);
        verify(!model.hasChanges);
    }

    function test_changes_can_be_discarded() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const dialog = findChild(window, "changesDialog");
        model.addBox();
        window.openAfterAsking(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        tryCompare(dialog, "opened", true);
        compare(model.objectCount, 1);
        dialog.discarded();
        tryCompare(model, "objectCount", 2);
        verify(!model.hasChanges);
    }
}
