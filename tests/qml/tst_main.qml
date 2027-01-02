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

    Component {
        id: controlsComponent

        ControlsModel {}
    }

    Component {
        id: iconComponent

        ToolIcon {}
    }

    function cleanup() {
        UserSettings.listWidth = 280;
        UserSettings.designMode = false;
        UserSettings.originInMiddle = false;
        UserSettings.groundStep = 0;
    }

    function test_buttons_add_a_box_and_undo_it() {
        const window = createTemporaryObject(mainComponent, testCase);
        verify(waitForRendering(window.contentItem));
        const model = (findChild(window, "viewport") as Viewport).document;
        compare(model.objectCount, 0);

        if (!window.viewportAvailable)
            skip("no graphics driver");
        mouseClick(toolOf(window, "insert.box"));
        compare(model.objectCount, 1);
        compare(model.undoName, "Add Box");
        mouseClick(toolOf(window, "edit.undo"));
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

    function test_a_file_from_the_file_manager_never_replaces_another() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        testFiles.openFromSystem(Qt.resolvedUrl("../data/crossing.3mf"));
        tryVerify(() => model.fileName === "crossing.3mf");
        verify(findChild(window, "statusText").text.includes("Plate: 256 × 256 mm"));
        model.addBox();
        testFiles.openFromSystem(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        const other = Windows.current as Main;
        verify(other !== window);
        const opened = (findChild(other, "viewport") as Viewport).document;
        tryVerify(() => opened.fileName === "painted_and_open.3mf");
        compare(model.fileName, "crossing.3mf");
        verify(model.hasChanges);
        other.close();
    }

    function test_says_what_dropping_will_do() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const area = findChild(window, "dropArea");
        const project = Qt.resolvedUrl("../data/crossing.3mf");
        const notes = testFiles.url("notes.txt");
        const stl = testFiles.url("klein é.stl");
        area.offer([notes]);
        verify(area.description.includes("can't open"));
        area.offer([stl]);
        compare(area.description, "Open “klein é.stl”");
        area.offer([notes, stl]);
        verify(area.description.startsWith("Open “klein é.stl”\n"));
        verify(area.description.endsWith("1"));
        area.offer([stl, stl]);
        compare(area.description, "Add 2 files to the plate");
        area.offer([stl, project]);
        compare(area.description, "Open a project, or add 2 files");

        verify(!area.finish([notes]));
        const message = findChild(window, "messageDialog");
        tryCompare(message, "opened", true);
        message.close();
        verify(area.finish([project]));
        tryVerify(() => model.objectCount > 0 && model.fileName !== "");
        area.offer([stl]);
        compare(area.description, "Make a new project with “klein é.stl”, or add to the plate");
        area.offer([project]);
        compare(area.description, "Open “crossing.3mf”, or add its objects");
    }

    function test_the_drop_goes_to_the_plate_under_the_pointer() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const area = findChild(window, "dropArea");
        model.open(Qt.resolvedUrl("../data/two_plates.3mf"));
        tryVerify(() => model.fileName !== "");
        compare(model.plateCount, 2);
        // From above, so that both are in sight.
        view.trigger("view.top");
        for (let i = 0; i < 20; ++i)
            mouseWheel(view, view.width / 2, view.height / 2, 0, -120);
        waitForRendering(view);
        area.offer([testFiles.url("a.stl")]);
        // Somewhere in the view is each of the first two.
        const plates = new Set();
        for (let x = 5; x < view.width; x += 10) {
            const place = view.mapToItem(area, x, view.height / 2);
            area.pointAt(place.x, place.y);
            plates.add(area.description);
        }
        verify(plates.has("Make a new project with “a.stl”, or add to plate 1"));
        verify(plates.has("Make a new project with “a.stl”, or add to plate 2"));
    }

    // One that says it is 20 mm large.
    function stl(): string {
        return smallStl().replace(/0\.02/g, "20");
    }

    function test_several_files_are_added_as_one_step() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const files = ["a.stl", "missing.stl", "b.stl", "notes.txt", "c.stl"].map(name => testFiles.url(name));
        testFiles.write(files[0], stl());
        testFiles.write(files[2], stl());
        testFiles.write(files[3], "hello");
        testFiles.write(files[4], stl());
        model.addBox();
        verify(findChild(window, "dropArea").finish(files));
        const dialog = findChild(window, "addDialog");
        tryCompare(dialog, "opened", true);
        verify(!dialog.isProject);
        mouseClick(findChild(dialog, "addObjectsButton"));
        // The others were added all the same.
        const message = findChild(window, "messageDialog");
        tryCompare(message, "opened", true);
        verify(message.message.includes("missing.stl"));
        verify(message.message.includes("notes.txt"));
        verify(!message.message.includes("a.stl"));
        compare(model.objectCount, 4);
        compare(model.selectedCount, 3);
        compare(model.undoName, "Add Files");
        compare(model.fileName, "");
        model.undo();
        compare(model.objectCount, 1);
    }

    function test_a_folder_brings_the_files_directly_inside() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const area = findChild(window, "dropArea");
        const folder = testFiles.url("folder");
        for (const name of ["b.stl", "a.stl", "notes.txt", "deeper/c.stl"])
            testFiles.write(testFiles.url("folder/" + name), stl());
        area.offer([folder]);
        compare(area.description, "Add 2 files to the plate");
        verify(area.files[0].toString().endsWith("/a.stl"));
        verify(area.finish([folder]));
        tryCompare(model, "objectCount", 2);
        const message = findChild(window, "messageDialog");
        verify(!message.visible);

        const deeper = testFiles.url("texts");
        testFiles.write(testFiles.url("texts/notes.txt"), "hello");
        verify(!area.finish([deeper]));
        tryCompare(message, "opened", true);
        verify(message.message.includes("any file in this folder"));
    }

    function test_asks_before_adding_a_folder_with_many_files() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const area = findChild(window, "dropArea");
        const folder = testFiles.url("many");
        for (let i = 0; i < 21; ++i)
            testFiles.write(testFiles.url(`many/${i}.stl`), stl());
        const dialog = findChild(window, "manyFilesDialog");
        area.finish([folder]);
        tryCompare(dialog, "opened", true);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(model.objectCount, 0);
        area.finish([folder]);
        tryCompare(dialog, "opened", true);
        mouseClick(findChild(dialog, "addFolderButton"));
        tryCompare(model, "objectCount", 21);

        // One question is enough. This one also says how many.
        area.finish([folder]);
        tryCompare(findChild(window, "addDialog"), "opened", true);
        verify(!dialog.visible);
    }

    function test_asks_whether_models_make_a_new_project() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const area = findChild(window, "dropArea");
        const files = ["one.stl", "two.stl"].map(name => testFiles.url(name));
        testFiles.write(files[0], stl());
        testFiles.write(files[1], stl());
        const dialog = findChild(window, "addDialog");
        const changes = findChild(window, "changesDialog");
        model.addBox();
        model.addBox();

        area.finish([files[0]]);
        tryCompare(dialog, "opened", true);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(model.objectCount, 2);

        area.finish([files[0]]);
        tryCompare(dialog, "opened", true);
        mouseClick(findChild(dialog, "openProjectButton"));
        tryCompare(changes, "opened", true);
        changes.discarded();
        tryCompare(model, "displayName", "one.stl");
        compare(model.objectCount, 1);
        verify(!model.hasChanges);
        tryCompare(changes, "visible", false);

        // Nothing would be lost, so there is no other question.
        area.finish(files);
        tryCompare(dialog, "opened", true);
        mouseClick(findChild(dialog, "openProjectButton"));
        tryCompare(model, "objectCount", 2);
        compare(model.displayName, "");
        compare(model.undoName, "Add Files");
    }

    function test_the_unit_is_asked_once_for_all_files() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const files = ["small 1.stl", "large.stl", "small 2.stl"].map(name => testFiles.url(name));
        testFiles.write(files[0], smallStl());
        testFiles.write(files[1], stl());
        testFiles.write(files[2], smallStl());
        const dialog = findChild(window, "unitDialog");
        model.add(files, Qt.point(100, 100));
        tryCompare(dialog, "opened", true);
        compare(dialog.fileCount, 2);
        compare(dialog.fileName, "small 1.stl");
        dialog.reject();
        compare(model.objectCount, 0);
        tryCompare(dialog, "visible", false);

        model.add(files, Qt.point(100, 100));
        tryCompare(dialog, "opened", true);
        dialog.accept();
        compare(model.objectCount, 3);
        // All of them are 20 mm wide now.
        model.selectAll();
        verify(model.selectionSize[0] < 80);
        verify(model.selectionSize[2] > 19);
    }

    function test_asks_whether_to_open_a_project_or_add_its_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const area = findChild(window, "dropArea");
        const project = Qt.resolvedUrl("../data/crossing.3mf");
        const file = testFiles.url("beside.stl");
        testFiles.write(file, stl());
        model.addBox();
        const dialog = findChild(window, "addDialog");

        verify(area.finish([project]));
        tryCompare(dialog, "opened", true);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(model.objectCount, 1);

        area.finish([project]);
        tryCompare(dialog, "opened", true);
        mouseClick(findChild(dialog, "addObjectsButton"));
        tryVerify(() => model.objectCount > 1);
        compare(model.undoName, "Add File");
        compare(model.fileName, "");
        const added = model.objectCount - 1;

        // As a project, the other file is added to it.
        area.finish([file, project]);
        tryCompare(dialog, "opened", true);
        mouseClick(findChild(dialog, "openProjectButton"));
        const changes = findChild(window, "changesDialog");
        tryCompare(changes, "opened", true);
        changes.discarded();
        tryVerify(() => model.fileName === "crossing.3mf" && model.objectCount === added + 1);
        compare(model.undoName, "Add File");
        verify(model.hasChanges);
    }

    function test_canceling_adds_nothing() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const file = testFiles.url("stopped.stl");
        testFiles.write(file, stl());
        model.add([file, file], Qt.point(0, 0));
        verify(model.loadingName.includes("1 of 2"));
        model.cancelOpening();
        compare(model.loadingName, "");
        wait(200);
        compare(model.objectCount, 0);
        // Files that come while others are being read join them.
        model.add([file], Qt.point(0, 0));
        model.add([file], Qt.point(0, 0));
        tryCompare(model, "objectCount", 2);
        model.undo();
        compare(model.objectCount, 0);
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

    // A button of the toolbar.
    function toolOf(window: var, actionId: string): IconButton {
        return findChild(findChild(window, "mainToolBar").contentItem, "tool:" + actionId) as IconButton;
    }

    // Clicks a button of the toolbar. How wide a tab is depends on the font, so it may have to be scrolled.
    function clickTool(window: var, tool: IconButton) {
        findChild(window, "mainToolBar").show(tool);
        mouseClick(tool);
    }

    // Opens a tab of the toolbar.
    function showTab(window: var, name: string) {
        const names = ["Insert", "Arrange", "Combine", "Modify", "Paint", "Check", "View"];
        findChild(window, "mainToolBar").currentTab = names.indexOf(name);
        verify(waitForPolish(window));
    }

    function test_every_command_is_in_one_menu() {
        const window = createTemporaryObject(mainComponent, testCase);
        const found = [];
        const look = menu => {
            const letters = [];
            let entries = 0;
            for (let i = 0; i < menu.count; ++i) {
                const item = menu.itemAt(i);
                if (item.text === undefined)
                    continue;
                ++entries;
                const letter = item.text.match(/&(.)/);
                if (letter)
                    letters.push(letter[1].toLowerCase());
                if (item.subMenu)
                    look(item.subMenu);
                else if (item.actionId)
                    found.push(item.actionId);
            }
            verify(entries <= 17, menu.title);
            compare(letters.length, new Set(letters).size, menu.title + " " + letters);
        };
        const menus = window.menuBar.menus;
        compare(menus.map(menu => menu.title.replace("&", "")), ["File", "Edit", "Insert", "Object", "Arrange", "Combine", "Modify", "Paint", "Check", "View", "Help"]);
        compare(new Set(menus.map(menu => menu.title.match(/&(.)/)[1].toLowerCase())).size, menus.length);
        menus.forEach(look);
        compare(found.length, new Set(found).size);
        const all = [...Controls.viewActions, ...Controls.windowActions];
        compare(all.filter(id => !found.includes(id)), []);
    }

    function test_keys_show_the_handles_and_numbers_for_a_mesh() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const tool = findChild(window, "meshEditTool") as MeshEditTool;
        const change = findChild(window, "meshChangeTool") as MeshChangeTool;
        const bar = findChild(window, "meshChangeBar") as MeshChangeBar;
        const distance = findChild(bar, "meshChangeDistance") as NumberField;
        view.trigger("insert.box");
        view.trigger("edit.mesh");
        tryCompare(findChild(window, "meshEnterDialog"), "opened", true);
        findChild(window, "meshEnterDialog").accept();
        tool.enter(false);
        tryVerify(() => !tool.isWorking);
        view.trigger("select.all");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        tryCompare(window, "hasOpenDialog", false);
        verify(!bar.visible);
        keyClick(Qt.Key_W);
        verify(bar.visible);
        compare(change.mode, MeshChangeTool.Move);
        keyClick(Qt.Key_T);
        compare(change.mode, MeshChangeTool.Extrude);
        verify(waitForPolish(window));
        // While a number is typed, the keys belong to it.
        mouseClick(distance);
        verify(bar.hasKeyboard);
        keyClick(Qt.Key_W);
        compare(change.mode, MeshChangeTool.Extrude);
        keyClick(Qt.Key_Escape);
        verify(!bar.hasKeyboard);
        keyClick(Qt.Key_T);
        compare(change.mode, MeshChangeTool.Off);
        verify(!bar.visible);
    }

    function test_the_mesh_toolbar_rebuilds_and_repairs() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const tool = findChild(window, "meshEditTool") as MeshEditTool;
        const change = findChild(window, "meshChangeTool") as MeshChangeTool;
        const bar = findChild(window, "meshToolBar") as MeshToolBar;
        view.trigger("insert.box");
        view.trigger("edit.mesh");
        tryCompare(findChild(window, "meshEnterDialog"), "opened", true);
        findChild(window, "meshEnterDialog").accept();
        tool.enter(false);
        tryVerify(() => !tool.isWorking);
        window.requestActivate();
        tryCompare(window, "active", true);
        tryCompare(window, "hasOpenDialog", false);
        verify(waitForPolish(window));
        const rebuild = findChild(bar, "meshTool:mesh.wrap") as IconButton;
        verify(rebuild.usable);
        verify(rebuild.tip !== "");
        mouseClick(rebuild);
        compare(change.mode, MeshChangeTool.Wrap);
        verify(rebuild.isOn);
        mouseClick(rebuild);
        compare(change.mode, MeshChangeTool.Off);
        const thicken = findChild(bar, "meshTool:mesh.thicken") as IconButton;
        verify(thicken.usable);
        mouseClick(thicken);
        compare(change.mode, MeshChangeTool.Thicken);
        verify(thicken.isOn);
        mouseClick(thicken);
        compare(change.mode, MeshChangeTool.Off);
        const repair = findChild(bar, "meshTool:mesh.repair") as IconButton;
        verify(repair.tip !== "");
        mouseClick(repair);
        tryCompare(repair.menu, "opened", true);
        const items = [];
        for (let i = 0; i < repair.menu.count; ++i) {
            const item = repair.menu.itemAt(i) as ActionItem;
            if (item)
                items.push(item);
        }
        compare(items.length, 11);
        verify(items.every(item => item.enabled));
        mouseClick(items.find(item => item.actionId === "mesh.stitch"));
        compare(change.mode, MeshChangeTool.Stitch);
    }

    function test_a_selection_gets_a_name_and_a_lasso_is_shown() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const tool = findChild(window, "meshEditTool") as MeshEditTool;
        const dialog = findChild(window, "meshSaveDialog");
        const field = findChild(dialog, "selectionNameField");
        const line = findChild(window, "lassoLine") as Item;
        view.trigger("insert.sphere");
        view.trigger("edit.mesh");
        tryCompare(findChild(window, "meshEnterDialog"), "opened", true);
        findChild(window, "meshEnterDialog").accept();
        tool.enter(false);
        tryVerify(() => !tool.isWorking);
        tryCompare(window, "hasOpenDialog", false);
        waitForPolish(window);
        mouseClick(findChild(findChild(window, "meshToolBar"), "meshTool:mesh.lasso"));
        verify(tool.hasLasso);
        const [x, y] = [view.width / 2, view.height / 2];
        mousePress(view, x - 60, y - 60, Qt.LeftButton, Qt.ShiftModifier);
        mouseMove(view, x + 60, y - 60, -1, Qt.LeftButton);
        mouseMove(view, x + 60, y + 60, -1, Qt.LeftButton);
        verify(line.visible);
        mouseRelease(view, x + 60, y + 60, Qt.LeftButton, Qt.ShiftModifier);
        verify(!line.visible);

        tool.selectAll();
        view.trigger("mesh.save_selection");
        tryCompare(dialog, "opened", true);
        verify(window.hasOpenDialog);
        compare(field.text, "Selection 1");
        field.text = "  ";
        verify(!findChild(dialog, "selectionSaveButton").enabled);
        field.text = "All of it";
        mouseClick(findChild(dialog, "selectionSaveButton"));
        tryCompare(window, "hasOpenDialog", false);
        compare(tool.saved[0].name, "All of it");
        verify(tool.isNameUsed("All of it"));
    }

    function test_the_brush_has_a_size_and_steps_for_undo() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const tool = findChild(window, "meshEditTool") as MeshEditTool;
        const bar = findChild(window, "meshToolBar") as MeshToolBar;
        const size = findChild(bar, "meshReachAngle") as NumberField;
        const circle = findChild(window, "brushCircle") as Item;
        view.trigger("insert.sphere");
        const step = view.document.undoName;
        view.trigger("edit.mesh");
        tryCompare(findChild(window, "meshEnterDialog"), "opened", true);
        findChild(window, "meshEnterDialog").accept();
        tool.enter(false);
        tryVerify(() => !tool.isWorking);
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        tryCompare(window, "hasOpenDialog", false);
        view.trigger("view.zoom_to_selection");
        verify(!size.visible);
        verify(!circle.visible);
        keyClick(Qt.Key_B);
        compare(tool.reach, MeshEditTool.Brush);
        verify(size.visible);
        keyClick(Qt.Key_BracketRight);
        compare(tool.brushSize, 48);
        keyClick(Qt.Key_BracketLeft);
        compare(tool.brushSize, 40);
        compare(size.text, "40");
        verify(waitForPolish(window));
        mouseClick(size);
        verify(bar.hasKeyboard);
        size.selectAll();
        keyClick(Qt.Key_6);
        keyClick(Qt.Key_0);
        keyClick(Qt.Key_Return);
        compare(tool.brushSize, 60);
        const x = view.width / 2;
        const y = view.height / 2;
        mousePress(view, x - 30, y);
        mouseMove(view, x + 30, y, -1, Qt.LeftButton);
        verify(circle.visible);
        compare(circle.width, 60);
        mouseRelease(view, x + 30, y);
        const count = tool.count;
        verify(count > 0);
        keySequence("Ctrl+Z");
        compare(tool.count, 0);
        compare(view.document.undoName, step);
        keySequence("Ctrl+Y");
        compare(tool.count, count);
        // With no steps of selecting left, it is the turn of the document.
        keySequence("Ctrl+Z");
        keySequence("Ctrl+Z");
        compare(view.document.objectCount, 0);
        verify(!tool.isActive);
    }

    function test_shells_take_the_place_of_the_objects_and_can_be_extracted() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const view = findChild(window, "viewport") as Viewport;
        const tool = findChild(window, "meshEditTool") as MeshEditTool;
        const panel = findChild(window, "meshPanel") as Item;
        const shells = findChild(window, "shellList") as ListView;
        const dialog = findChild(window, "meshExtractDialog");
        const button = findChild(dialog, "extractButton") as Item;
        model.open(Qt.resolvedUrl("../data/two_shells.stl"));
        tryCompare(model, "objectCount", 1);
        const width = view.width;
        view.trigger("select.all");
        verify(!panel.visible);
        view.trigger("edit.mesh");
        verify(panel.visible);
        compare(view.width, width);
        tryCompare(shells, "count", 2);
        waitForItemPolished(shells);
        mouseClick(shells.itemAtIndex(1));
        compare(tool.summary, "1 shell");
        compare(shells.currentIndex, 1);
        // The view shows which one the pointer is on, also when it comes from there.
        mouseMove(view, 20, view.height - 20);
        compare(tool.hoveredLineCount(), 0);
        mouseMove(shells.itemAtIndex(0));
        wait(50);
        compare(tool.hoveredLineCount(), 12);
        clickTool(window, findChild(window, "meshTool:mesh.extract"));
        tryCompare(dialog, "opened", true);
        verify(button.enabled);
        mouseClick(button);
        tryCompare(model, "objectCount", 2);
        tryCompare(shells, "count", 1);

        // Nothing would be left of the other one.
        waitForItemPolished(shells);
        mouseClick(shells.itemAtIndex(0));
        mouseClick(findChild(window, "extractShellsButton"));
        tryCompare(dialog, "opened", true);
        verify(!button.enabled && (findChild(dialog, "extractObstacle") as Item).visible);
        findChild(dialog, "extractKeeps").toggle();
        findChild(dialog, "extractKeeps").toggled();
        verify(tool.keepsOriginal && button.enabled);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        tool.isActive = false;
        verify(!panel.visible);
    }

    function test_editing_a_mesh_has_its_own_toolbar_and_keys() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
        const view = findChild(window, "viewport") as Viewport;
        const tool = findChild(window, "meshEditTool") as MeshEditTool;
        const bar = findChild(window, "meshToolBar") as Item;
        const usual = findChild(window, "mainToolBar") as Item;
        view.document.addBox();
        verify(!bar.visible && usual.visible);
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.mesh"));
        const enter = findChild(window, "meshEnterDialog");
        tryCompare(enter, "opened", true);
        verify(!findChild(window, "meshEnterAlone").visible);
        mouseClick(findChild(window, "meshEnterAll"));
        tryCompare(enter, "visible", false);
        verify(bar.visible && !usual.visible);
        tryVerify(() => tool.isEditing && !tool.isWorking);
        // Whatever is chosen, it stays in one row, so that the view doesn't move.
        const height = bar.height;
        window.width = window.minimumWidth;
        tool.reach = MeshEditTool.Smooth;
        waitForItemPolished(bar);
        compare(bar.height, height);
        tool.reach = MeshEditTool.One;
        // The number keys mean something else now, and so do those for deleting and selecting all.
        const azimuth = view.azimuth;
        keyClick("1");
        compare(tool.kind, MeshEditTool.Vertices);
        compare(view.azimuth, azimuth);
        keyClick("4");
        compare(tool.kind, MeshEditTool.Shells);
        keyClick("3");
        keyClick("A", Qt.ControlModifier);
        compare(tool.count, 12);
        keyClick(Qt.Key_Escape);
        compare(tool.count, 0);
        waitForItemPolished(bar);
        mouseClick(view, view.width / 2, view.height / 2);
        compare(tool.count, 1);
        compare(findChild(window, "meshModeText").text, "Selected: 1 triangle");
        mouseClick(findChild(bar, "meshTool:mesh.grow"));
        verify(tool.count > 1);
        keyClick(Qt.Key_Delete);
        tryVerify(() => view.document.triangleCount < 12);
        tryVerify(() => !tool.isWorking);
        // The hole that this made is a fault, which has keys to go to it.
        const faults = findChild(window, "meshFaultModel") as MeshFaultModel;
        tryCompare(faults, "isChecked", true);
        keyClick("N");
        compare(faults.currentText, "Hole 1 of 1");
        compare(tool.kind, MeshEditTool.Edges);
        verify(tool.count > 0);
        keyClick("N", Qt.ShiftModifier);
        compare(faults.currentRow, 0);
        keyClick(Qt.Key_Return, Qt.ControlModifier);
        const leave = findChild(window, "meshLeaveDialog");
        tryCompare(leave, "opened", true);
        mouseClick(findChild(window, "meshLeaveBack"));
        tryCompare(leave, "visible", false);
        verify(tool.isEditing);
        mouseClick(findChild(window, "meshModeDone"));
        tryCompare(leave, "opened", true);
        mouseClick(findChild(window, "meshLeaveKeep"));
        tryCompare(tool, "isActive", false);
        tryCompare(leave, "visible", false);
        verify(!bar.visible && usual.visible);
        compare(view.document.selectedCount, 1);
        keyClick("1");
        verify(view.azimuth !== azimuth);
    }

    function test_dark_for_now_does_not_change_the_setting() {
        const window = createTemporaryObject(mainComponent, testCase);
        const tool = toolOf(window, "view.dark_for_now");
        UserSettings.appearance = 1;
        tryVerify(() => !window.isDark && !tool.isOn);
        mouseClick(tool);
        tryVerify(() => window.isDark && tool.isOn);
        compare(UserSettings.appearance, 1);
        mouseClick(tool);
        tryVerify(() => !window.isDark && !tool.isOn);
        // Choosing in the settings ends it, also if that is what was chosen before.
        mouseClick(tool);
        tryVerify(() => window.isDark);
        UserSettings.appearance = 1;
        tryVerify(() => !window.isDark);
        UserSettings.appearance = 0;
    }

    function test_the_object_list_can_be_hidden() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const list = findChild(window, "objectList");
        const tool = toolOf(window, "view.show_object_list");
        view.document.addBox();
        verify(list.visible && tool.isOn);
        const width = view.width;
        mouseClick(tool);
        // The sizes of the box stay.
        verify(!list.visible && !tool.isOn && findChild(window, "primitivePanel").visible);
        // They are on a card, and the view has the whole width.
        tryCompare(view, "width", window.width);
        verify(view.width > width);
        view.document.clearSelection();
        verify(!findChild(window, "propertiesPane").visible);
        compare(view.width, window.width);
        // A name is typed in the list.
        view.document.selectAll();
        view.trigger("edit.rename");
        verify(list.visible && tool.isOn);
        compare(list.renamedRow >= 0, true);
    }

    function test_a_narrow_window_has_all_tools_beside_the_tabs() {
        const window = createTemporaryObject(mainComponent, testCase);
        const bar = findChild(window, "mainToolBar");
        const undo = toolOf(window, "edit.undo");
        const last = toolOf(window, "view.show_object_list");
        const fits = () => last.mapToItem(bar, last.width, 0).x <= bar.width;
        window.width = 1600;
        // Windows makes no window wider than the screen, which may have no room for the names.
        tryVerify(() => undo.showsName || window.width < 1600);
        tryVerify(fits);
        window.width = window.minimumWidth;
        tryVerify(() => !undo.showsName);
        tryVerify(fits);
    }

    function test_the_toolbar_changes_the_view_style() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        showTab(window, "View");
        const [shaded, wireframe] = ["shaded", "wireframe"].map(name => toolOf(window, "view." + name));
        verify(shaded.isOn && !wireframe.isOn);
        clickTool(window, wireframe);
        compare(UserSettings.viewStyle, 2);
        verify(!shaded.isOn && wireframe.isOn);
        // Another click changes nothing, since one of them is always on.
        clickTool(window, wireframe);
        compare(UserSettings.viewStyle, 2);
        verify(wireframe.isOn && findChild(wireframe, "onMark").visible);
        UserSettings.viewStyle = 0;
        verify(!findChild(wireframe, "onMark").visible);

        const [perspective, orthographic] = ["perspective", "orthographic"].map(name => toolOf(window, name));
        verify(perspective.isOn);
        clickTool(window, perspective);
        verify(!UserSettings.orthographic);
        clickTool(window, orthographic);
        verify(UserSettings.orthographic && orthographic.isOn && !perspective.isOn);
        UserSettings.orthographic = false;
    }

    function test_toggles_of_the_toolbar_follow_what_they_stand_for() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const view = findChild(window, "viewport") as Viewport;
        showTab(window, "Check");
        const measure = toolOf(window, "view.measure");
        clickTool(window, measure);
        verify(findChild(window, "measureTool").isActive && measure.isOn);
        view.trigger("view.measure");
        verify(!measure.isOn && !findChild(measure, "onMark").visible);
        showTab(window, "View");
        const cube = toolOf(window, "view.show_cube");
        const before = UserSettings.showCube;
        clickTool(window, cube);
        compare(UserSettings.showCube, !before);
        compare(cube.isOn, !before);
        UserSettings.showCube = before;
        compare(findChild(cube, "onMark").visible, before);
    }

    function test_the_toolbar_says_what_is_needed() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const view = findChild(window, "viewport") as Viewport;
        showTab(window, "Combine");
        const merge = toolOf(window, "edit.merge");
        verify(!merge.usable);
        clickTool(window, merge);
        compare(findChild(window, "solidTool").mode, -1);
        mouseMove(merge, 10, 10);
        tryVerify(() => merge.showsHint);
        verify(merge.hint.includes("two or more"), merge.hint);
        mouseMove(view, 10, 10);
        view.trigger("insert.box");
        view.trigger("insert.box");
        view.trigger("select.all");
        verify(merge.usable);
        verify(!merge.hint.includes("two or more"));
        clickTool(window, merge);
        compare(findChild(window, "solidTool").mode, 0);
    }

    function test_menus_of_the_toolbar_open() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const view = findChild(window, "viewport") as Viewport;
        view.trigger("insert.box");
        clickTool(window, toolOf(window, "holes"));
        const menu = findChild(window, "toolHoleMenu");
        tryCompare(menu, "opened", true);
        compare(menu.count, 10);
        mouseClick(menu.itemAt(1));
        verify(view.document.hasHoles);
        compare(view.document.undoName, "Add Cylinder as Hole");
    }

    function test_every_button_of_the_toolbar_has_a_picture() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const bar = findChild(window, "mainToolBar");
        const buttons = [];
        const visit = item => {
            if (item.objectName.startsWith("tool:"))
                buttons.push(item);
            for (const child of item.children)
                visit(child);
        };
        visit(bar.contentItem);
        verify(buttons.length > 40, buttons.length);
        const known = iconComponent.createObject(testCase, {
            name: ""
        }).names();
        for (const button of buttons)
            verify(known.includes(button.actionId), button.actionId);
        const high = bar.height;
        UserSettings.showToolNames = false;
        verify(waitForPolish(window));
        verify(bar.height < high);
        // The tooltip has the name then, even if there are no others.
        const box = toolOf(window, "insert.box");
        verify(box.hint.startsWith("Box\n"), box.hint);
        UserSettings.showTooltips = false;
        compare(box.hint, "Box");
        UserSettings.showToolNames = true;
        compare(box.hint, "");
        UserSettings.showTooltips = true;
    }

    function test_every_button_of_the_toolbar_has_a_tooltip() {
        const window = createTemporaryObject(mainComponent, testCase);
        const buttons = [];
        const visit = item => {
            if (item.objectName.startsWith("tool:"))
                buttons.push(item);
            for (const child of item.children)
                visit(child);
        };
        visit(findChild(window, "mainToolBar").contentItem);
        verify(buttons.length > 40, buttons.length);
        for (const button of buttons) {
            verify(button.tip.endsWith("."), button.actionId);
            verify(button.hint.startsWith(button.showsName ? button.tip : button.text + "\n" + button.tip), button.actionId);
            // Says what is needed when it is dimmed. These never are.
            const isAlwaysUsable = ["file.open", "view.dark_for_now", "view.show_object_list"].includes(button.actionId);
            verify(isAlwaysUsable || button.need.endsWith("."), button.actionId);
        }
    }

    function test_tooltips_show_the_shortcut_that_is_set() {
        const window = createTemporaryObject(mainComponent, testCase);
        const inputs = createTemporaryObject(controlsComponent, testCase) as ControlsModel;
        const settle = toolOf(window, "arrange.settle");
        verify(settle.hint.endsWith("Shortcut: S"), settle.hint);
        inputs.reset("arrange.settle");
        inputs.add("arrange.settle", "Ctrl+J");
        inputs.remove("arrange.settle", "S");
        // A Mac shows it in its own way.
        tryVerify(() => settle.hint.endsWith("Shortcut: " + inputs.textOf("Ctrl+J")), 1000, settle.hint);
        inputs.reset("arrange.settle");
        tryVerify(() => settle.hint.endsWith("Shortcut: S"));
    }

    function test_tooltips_can_be_turned_off() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const view = findChild(window, "viewport") as Viewport;
        showTab(window, "Insert");
        const box = toolOf(window, "insert.box");
        mouseMove(box, 10, 10);
        tryVerify(() => box.showsHint);
        verify(UserSettings.showTooltips);
        findChild(window, "showTooltipsItem").action.trigger();
        verify(!UserSettings.showTooltips);
        tryVerify(() => !box.showsHint);
        UserSettings.showTooltips = true;
        tryVerify(() => box.showsHint);
        mouseMove(view, 10, 10);
        tryVerify(() => !box.showsHint);
    }

    function test_a_dimmed_button_of_a_bar_says_what_is_missing() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const view = findChild(window, "viewport") as Viewport;
        view.trigger("insert.box");
        view.trigger("arrange.place_against");
        const apply = findChild(window, "placeApply");
        verify(!apply.enabled);
        verify(apply.need.startsWith("Click a flat face"), apply.need);
        const tip = findChild(apply, "helpTip");
        verify(waitForItemPolished(apply));
        mouseMove(apply, 10, 10);
        tryVerify(() => tip.isOpen);
        compare(tip.shown, apply.need);
        mouseMove(apply, -40, 10);
        tryVerify(() => !tip.isOpen);
        const back = findChild(window, "placeBack");
        compare(back.tip, "");
        compare(findChild(back, "helpTip").shown, "");
    }

    function test_a_narrow_toolbar_scrolls() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        showTab(window, "Arrange");
        const bar = findChild(window, "mainToolBar");
        const [left, right] = ["scrollToolsLeft", "scrollToolsRight"].map(name => findChild(window, name));
        const last = toolOf(window, "arrange.on_plates");
        const isInside = item => {
            const x = item.mapToItem(bar, 0, 0).x;
            return x >= 0 && x + item.width <= bar.width;
        };
        // How wide the tools are depends on the font.
        window.width = 1400;
        tryVerify(() => !right.visible);
        window.minimumWidth = 600;
        window.width = last.mapToItem(bar, last.width / 2, 0).x;
        tryVerify(() => right.visible && !left.enabled);
        verify(!isInside(last));
        for (let i = 0; i < 10 && right.enabled; ++i)
            mouseClick(right);
        verify(isInside(last) && left.enabled);
        // Another tab begins at its left end, and what the keyboard reaches comes into view.
        showTab(window, "Insert");
        verify(!left.enabled);
        const copies = toolOf(window, "edit.copies");
        verify(!isInside(copies));
        bar.show(copies);
        verify(isInside(copies));
        // Also where the upper row doesn't fit, as with a large font.
        window.width = 600;
        showTab(window, "Arrange");
        for (let i = 0; i < 20 && right.enabled; ++i)
            mouseClick(right);
        verify(isInside(right) && isInside(last));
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
        compare([0, 1].map(row => findChild(list.itemAtIndex(row), "repairMark").visible), [true, false]);

        const faults = findChild(window, "faultList");
        mouseClick(list.itemAtIndex(1));
        compare(model.selectedCount, 1);
        compare(faults.count, 0);
        mouseClick(list.itemAtIndex(0), 20, 10, Qt.LeftButton, Qt.ControlModifier);
        compare(model.selectedCount, 2);
        compare(faults.count, 1);
    }

    SignalSpy {
        id: openedSpy

        signalName: "opened"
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

    function test_another_programs_file_is_copied_exactly_until_it_is_changed() {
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
        model.save();
        tryCompare(savedSpy, "count", 2);
        verify(!model.hasChanges);
        model.open(copy);
        tryCompare(model, "objectCount", 3);
        verify(Qt.btoa(testFiles.read(copy)) !== Qt.btoa(testFiles.read(original)));
    }

    SignalSpy {
        id: exportedSpy
        signalName: "exported"
    }

    function test_a_file_can_be_opened_again_in_another_way() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const dialog = findChild(window, "unitDialog");
        const action = window.windowActions["file.open_again"];
        const file = testFiles.url("lying é.obj");
        testFiles.write(file, "v 0 0 0\nv 10 0 0\nv 0 20 0\nv 0 0 30\nf 1 3 2\nf 1 2 4\nf 2 3 4\nf 3 1 4\n");
        openedSpy.target = model;
        openedSpy.clear();
        model.addBox();
        verify(!action.enabled);
        model.open(file);
        tryCompare(openedSpy, "count", 1);
        model.selectAll();
        compare(model.selectionSize.map(Math.round), [10, 20, 30]);

        action.trigger();
        tryCompare(dialog, "opened", true);
        compare(findChild(dialog, "unitBox").currentText, "Millimeters");
        findChild(dialog, "unitBox").currentIndex = 1;
        findChild(dialog, "upBox").currentIndex = 1;
        verify(findChild(dialog, "unitResult").text.includes("300 mm"));
        dialog.accept();
        tryCompare(openedSpy, "count", 2);
        compare(model.objectCount, 1);
        model.selectAll();
        compare(model.selectionSize.map(Math.round), [100, 300, 200]);
        verify(!model.hasChanges);
        tryCompare(dialog, "visible", false);

        // It starts with what was chosen, and changes are not lost without asking.
        model.addBox();
        action.trigger();
        tryCompare(dialog, "opened", true);
        compare(findChild(dialog, "unitBox").currentText, "Centimeters");
        compare(findChild(dialog, "upBox").currentIndex, 1);
        dialog.accept();
        const changes = findChild(window, "changesDialog");
        tryCompare(changes, "opened", true);
        compare(model.objectCount, 2);
        changes.reject();

        // A file that has a unit, which isn't in the list.
        testFiles.write(testFiles.url("half.dae"), '<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">' + '<asset><unit meter="0.5"/><up_axis>Z_UP</up_axis></asset><library_geometries><geometry id="g"><mesh>' + '<source id="p"><float_array id="a" count="9">0 0 0 1 0 0 0 1 0</float_array><technique_common>' + '<accessor source="#a" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/>' + '<param name="Z" type="float"/></accessor></technique_common></source>' + '<vertices id="v"><input semantic="POSITION" source="#p"/></vertices><triangles count="1">' + '<input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p></triangles></mesh></geometry></library_geometries>' + '<library_visual_scenes><visual_scene id="s"><node id="n"><instance_geometry url="#g"/></node></visual_scene>' + '</library_visual_scenes><scene><instance_visual_scene url="#s"/></scene></COLLADA>');
        model.open(testFiles.url("half.dae"));
        tryCompare(openedSpy, "count", 3);
        tryCompare(changes, "visible", false);
        action.trigger();
        tryCompare(dialog, "opened", true);
        compare(findChild(dialog, "unitBox").currentText, "500 mm, as the file says");
        dialog.reject();
        compare(model.objectCount, 1);
    }

    function test_a_drawing_is_added_with_a_part_for_each_color() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const list = findChild(window, "objectList");
        view.trigger("insert.box");
        testFiles.write(testFiles.url("sign.svg"), '<svg width="40mm" height="20mm" viewBox="0 0 40 20"><rect width="40" height="20" fill="blue"/>' + '<circle cx="10" cy="10" r="5" fill="#fff"/><path fill="none" stroke="#fff" stroke-width="2" d="M20 5l10 10"/></svg>');
        model.add([testFiles.url("sign.svg")], Qt.point(-1, -1));
        tryCompare(model, "objectCount", 2);
        // The box, and the drawing with its two parts.
        tryCompare(list, "count", 4);
        fuzzyCompare(model.selectionSize[0], 40, 0.001);
        fuzzyCompare(model.selectionSize[1], 20, 0.001);
        fuzzyCompare(model.selectionSize[2], 3, 0.001);
        fuzzyCompare(model.selectionPosition[2], 0, 0.001);
    }

    function test_exports_everything_or_the_selection() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const exporter = findChild(window, "exporter");
        exportedSpy.target = exporter;
        exportedSpy.clear();
        verify(!window.windowActions["file.export"].enabled);
        compare(exporter.nameFilters, ["Binary glTF files (*.glb)", "glTF files (*.gltf)", "OBJ files (*.obj)", "PLY files (*.ply)", "STL files (*.stl)"]);
        compare(model.nameFilters.filter(filter => filter.startsWith("PLY")).length, 1);
        model.addBox();
        model.addBox();
        verify(window.windowActions["file.export"].enabled);
        const file = testFiles.url("export é.stl");
        exporter.exportTo(file, false);
        compare(exporter.fileName, "export é.stl");
        tryCompare(exportedSpy, "count", 1);
        compare(exporter.fileName, "");
        verify(findChild(window, "noticeBar").text.includes("“export é.stl” was exported."));
        // The document is as it was.
        verify(model.hasChanges);
        compare(model.fileName, "");
        compare(testFiles.read(file).byteLength, 84 + 2 * 12 * 50);

        // The one that was added last is selected.
        exporter.exportTo(file, true);
        tryCompare(exportedSpy, "count", 2);
        compare(testFiles.read(file).byteLength, 84 + 12 * 50);

        exporter.exportTo(testFiles.url("export.xyz"), false);
        const dialog = findChild(window, "messageDialog");
        tryCompare(dialog, "opened", true);
        verify(dialog.message.includes("export.xyz"));
    }

    function test_asks_before_an_export_replaces_a_second_file() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const exporter = findChild(window, "exporter");
        const dialog = findChild(window, "replaceDialog");
        exportedSpy.target = exporter;
        exportedSpy.clear();
        model.open(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        tryCompare(model, "fileName", "painted_and_open.3mf");
        const colors = testFiles.url("colored.mtl");
        testFiles.write(colors, "mine");
        exporter.exportTo(testFiles.url("colored.obj"), false);
        tryCompare(dialog, "opened", true);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(exporter.fileName, "");
        compare(String(testFiles.read(colors)), "mine");

        exporter.exportTo(testFiles.url("colored.obj"), false);
        tryCompare(dialog, "opened", true);
        dialog.accept();
        tryCompare(exportedSpy, "count", 1);
        verify(String(testFiles.read(colors)).includes("newmtl"));
    }

    function test_the_view_cube_turns_the_view() {
        const window = createTemporaryObject(mainComponent, testCase);
        const cube = findChild(window, "viewCube");
        const view = findChild(window, "viewport") as Viewport;
        if (!view.visible)
            skip("no graphics driver");
        view.trigger("view.front");
        const middle = cube.width / 2;
        // The right edge of the front, and then the corner above it.
        mouseClick(cube, middle + 27, middle);
        fuzzyCompare(view.azimuth, 45, 0.001);
        mouseClick(cube, middle, middle - 27);
        fuzzyCompare(view.azimuth, 45, 0.001);
        view.trigger("view.front");
        mouseClick(cube, middle, middle);
        fuzzyCompare(view.azimuth, 0, 0.001);

        mouseDrag(cube, middle, middle, -30, 0);
        verify(view.azimuth > 30, "azimuth: " + view.azimuth);

        // Beside the cube, the viewport gets the click.
        view.document.addBox();
        compare(view.document.selectedCount, 1);
        mouseClick(cube, 2, 2);
        compare(view.document.selectedCount, 0);

        window.windowActions["view.show_cube"].trigger();
        verify(!cube.visible);
        window.windowActions["view.show_cube"].trigger();
        verify(cube.visible);
    }

    function test_shows_the_license_of_everything() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.windowActions["help.about"].trigger();
        const dialog = findChild(window, "aboutDialog");
        tryCompare(dialog, "opened", true);
        compare(AboutInfo.licenses[0], "Mulciber");
        for (const name of ["Qt", "Parts of Qt", "LGPL-3.0", "Manifold", "JSON for Modern C++"])
            verify(AboutInfo.licenses.includes(name), name);
        for (const name of AboutInfo.licenses)
            verify(AboutInfo.licenseText(name).length > 500, name);
        const text = findChild(window, "licenseText");
        verify(text.text.includes("Apache License"));
        findChild(window, "licenseList").currentIndex = AboutInfo.licenses.indexOf("Expat");
        verify(text.text.includes("Permission is hereby granted"));
    }

    function test_saves_before_opening_the_slicer() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const output = testFiles.url("arguments é.txt");
        Slicer.current = 4;
        verify(Slicer.isOwn);
        verify(Slicer.problem !== "");
        Slicer.commandLine = `"${testFiles.argumentWriter()}" "${testFiles.nativePath(output)}" --a="b c" {file}`;
        compare(Slicer.problem, "");
        compare(Slicer.file, Slicer.Project);
        const action = window.windowActions["file.open_in_slicer"];
        compare(action.text, "Open in mulciber_argument_writer");
        Slicer.ownName = "My Slicer";
        compare(action.text, "Open in My Slicer");
        compare((findChild(window, "tool:file.open_in_slicer") as IconButton).text, "Open in My Slicer");
        verify(!action.enabled);

        watch(model);
        model.addBox();
        // To a shell, this would be more than a name.
        const file = testFiles.url("for 'the' $(slicer) & %PATH% 模.3mf");
        model.saveAs(file);
        tryCompare(savedSpy, "count", 1);
        model.addBox();
        action.trigger();
        const dialog = findChild(window, "slicerDialog");
        tryCompare(dialog, "opened", true);
        dialog.accept();
        tryCompare(savedSpy, "count", 2);
        verify(!model.hasChanges);
        tryVerify(() => testFiles.readText(output) !== "");
        compare(testFiles.readText(output), "--a=b c\n" + testFiles.nativePath(file) + "\n");
        Slicer.reset();
        Slicer.ownName = "";
        Slicer.current = 0;
        compare(Slicer.name, "Bambu Studio");
    }

    function test_sends_a_file_of_another_kind_to_the_slicer() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const output = testFiles.url("arguments of cura.txt");
        Slicer.current = 3;
        compare(Slicer.name, "UltiMaker Cura");
        compare(Slicer.file, Slicer.Stl);
        Slicer.commandLine = `"${testFiles.argumentWriter()}" "${testFiles.nativePath(output)}" {file}`;
        model.addBox();
        const action = window.windowActions["file.open_in_slicer"];
        compare(action.text, "Open in UltiMaker Cura");
        action.trigger();
        tryVerify(() => testFiles.readText(output) !== "");
        // Nothing was saved, and nothing was asked.
        verify(model.hasChanges);
        compare(model.fileName, "");
        const sent = testFiles.readText(output).trim();
        verify(sent.endsWith("Untitled.stl"), sent);
        compare(testFiles.read(testFiles.localUrl(sent)).byteLength, 84 + 12 * 50);
        verify(findChild(window, "noticeBar").text.includes("UltiMaker Cura"));

        testFiles.remove(output);
        Slicer.file = Slicer.Plain3mf;
        verify(Slicer.fileNote.includes("beside"));
        tryVerify(() => action.enabled);
        action.trigger();
        tryVerify(() => testFiles.readText(output) !== "");
        verify(testFiles.readText(output).trim().endsWith("Untitled.3mf"));
        Slicer.reset();
        compare(Slicer.file, Slicer.Stl);
        Slicer.current = 0;
    }

    function test_says_why_the_slicer_cannot_be_started() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        model.addBox();
        // It exists, but can't be started.
        const program = testFiles.url("no program.txt");
        testFiles.write(program, "not a program");
        Slicer.current = 1;
        Slicer.chooseProgram(program);
        compare(Slicer.commandLine, `"${testFiles.nativePath(program)}" {file}`);
        compare(Slicer.problem, "");
        Slicer.file = Slicer.Stl;
        const action = window.windowActions["file.open_in_slicer"];
        const dialog = findChild(window, "slicerProblemDialog");
        action.trigger();
        tryCompare(dialog, "opened", true);
        verify(dialog.title.includes("OrcaSlicer"));
        verify(dialog.message.includes("no program.txt"));
        dialog.reject();
        tryCompare(dialog, "visible", false);

        Slicer.commandLine = "/no/such/program {file}";
        action.trigger();
        tryCompare(dialog, "opened", true);
        verify(dialog.message.includes("/no/such/program"));
        // The settings are where that can be changed.
        dialog.accept();
        const field = findChild(window, "slicerCommandField");
        tryCompare(field, "visible", true);
        compare(field.text, "/no/such/program {file}");
        Slicer.reset();
        Slicer.current = 0;
    }

    function test_offers_to_load_what_another_program_saved() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const dialog = findChild(window, "conflictDialog");
        const file = testFiles.url("shared.3mf");
        const noticeChange = () => tryVerify(() => {
                model.checkFile();
                return dialog.opened;
            });
        testFiles.replace(file, Qt.resolvedUrl("../data/crossing.3mf"));
        model.open(file);
        tryCompare(model, "fileName", "shared.3mf");
        const before = model.objectCount;
        model.addBox();

        testFiles.replace(file, Qt.resolvedUrl("../data/painted_and_open.3mf"));
        noticeChange();
        verify(findChild(dialog.footer, "saveCopyButton").visible);
        mouseClick(findChild(dialog.footer, "keepButton"));
        tryCompare(dialog, "visible", false);
        compare(model.objectCount, before + 1);
        verify(!model.wasChangedOutside);

        testFiles.replace(file, Qt.resolvedUrl("../data/two_plates.3mf"));
        noticeChange();
        mouseClick(findChild(dialog.footer, "useOneButton"));
        tryCompare(model, "plateCount", 2);
        tryCompare(dialog, "visible", false);
        verify(!model.hasChanges);
    }

    function test_asks_before_replacing_what_another_program_saved() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const dialog = findChild(window, "conflictDialog");
        const file = testFiles.url("replaced.3mf");
        watch(model);
        model.addBox();
        model.saveAs(file);
        tryCompare(savedSpy, "count", 1);
        model.addBox();
        const other = Qt.resolvedUrl("../data/crossing.3mf");
        testFiles.replace(file, other);

        window.save();
        tryCompare(dialog, "opened", true);
        verify(dialog.isSaving);
        mouseClick(findChild(dialog.footer, "keepButton"));
        tryCompare(dialog, "visible", false);
        verify(model.hasChanges);
        verify(Qt.btoa(testFiles.read(file)) === Qt.btoa(testFiles.read(other)));

        window.save();
        tryCompare(dialog, "opened", true);
        mouseClick(findChild(dialog.footer, "useOneButton"));
        tryCompare(savedSpy, "count", 2);
        verify(!model.hasChanges);
        verify(!dialog.visible);
        model.open(file);
        tryCompare(model, "loadingName", "");
        compare(model.objectCount, 2);
    }

    function test_offers_unsaved_work_after_a_crash() {
        const file = testFiles.url("lost.3mf");
        testFiles.leaveUnsaved(file, Qt.resolvedUrl("../data/two_plates.3mf"));
        testFiles.leaveUnsaved(testFiles.url("unwanted.3mf"), Qt.resolvedUrl("../data/crossing.3mf"));
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const dialog = findChild(window, "recoverDialog");
        tryCompare(dialog, "opened", true);
        const list = findChild(dialog.contentItem, "recoverList");
        tryCompare(list, "count", 2);
        const rowOf = name => {
            const row = dialog.copies.findIndex(copy => copy.name === name);
            tryVerify(() => list.itemAtIndex(row) !== null);
            return list.itemAtIndex(row);
        };
        waitForRendering(dialog.contentItem);
        mouseClick(findChild(rowOf("unwanted.3mf"), "deleteCopyButton"));
        tryCompare(list, "count", 1);
        waitForRendering(dialog.contentItem);
        mouseClick(findChild(rowOf("lost.3mf"), "recoverButton"));
        tryCompare(model, "plateCount", 2);
        tryCompare(dialog, "visible", false);
        compare(model.fileUrl, file);
        verify(model.hasChanges);
        verify(window.title.includes("*"));
        // Now it belongs to this window.
        compare(model.findRecoverable().length, 0);
        testFiles.stopRecovery();
    }

    function test_says_what_saving_loses_and_can_be_canceled() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const copy = testFiles.url("copy.3mf");
        const dialog = findChild(window, "saveNotesDialog") as SaveNotesDialog;
        watch(model);
        model.open(Qt.resolvedUrl("../data/sliced.3mf"));
        tryCompare(model, "objectCount", 1);
        model.saveAs(copy);
        tryCompare(savedSpy, "count", 1);
        const before = Qt.btoa(testFiles.read(copy));

        model.selectAll();
        model.moveSelectionTo(0, 5);
        model.save();
        tryCompare(dialog, "opened", true);
        compare(dialog.notes.length, 1);
        verify(dialog.notes[0].includes("Plate 1"));
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(savedSpy.count, 1);
        verify(Qt.btoa(testFiles.read(copy)) === before);
        verify(model.hasChanges);

        model.save();
        tryCompare(dialog, "opened", true);
        dialog.accept();
        tryCompare(savedSpy, "count", 2);
        tryCompare(dialog, "visible", false);
        // It isn't said again.
        model.moveSelectionTo(0, 6);
        model.save();
        tryCompare(savedSpy, "count", 3);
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
        // Asks instead.
        tryCompare(findChild(window, "conflictDialog"), "opened", true);
        compare(savedSpy.count, 1);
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

    function test_numbers_move_turn_and_scale_the_selection() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "transformBar");
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const model = view.document;
        verify(!bar.visible);
        model.addBox();
        verify(bar.visible);
        window.requestActivate();
        tryVerify(() => window.active);

        const type = (axis, text) => {
            const field = findChild(bar, "number" + axis);
            field.forceActiveFocus();
            verify(bar.hasKeyboard);
            field.selectAll();
            for (const key of text)
                keyClick(key);
            keyClick(Qt.Key_Return);
            return field;
        };
        const field = type("X", "50");
        compare(field.text, "50.00");
        fuzzyCompare(model.selectionPosition[0], 50, 1e-9);
        compare(model.undoName, "Move");
        // While typing, keys belong to the number.
        keyClick(Qt.Key_Up);
        keyClick(Qt.Key_Backspace);
        compare(model.objectCount, 1);
        fuzzyCompare(model.selectionPosition[1], 128, 1e-9);
        keyClick(Qt.Key_Escape);
        compare(field.text, "50.00");
        verify(!bar.hasKeyboard);
        compare(model.selectedCount, 1);
        // And now to the object.
        keyClick(Qt.Key_Right);
        fuzzyCompare(model.selectionPosition[0], 51, 1e-9);

        keyClick("e");
        compare(view.arrangeTool, 1);
        compare(type("Z", "45").text, "0.0");
        fuzzyCompare(model.selectionSize[0], 20 * Math.SQRT2, 1e-3);
        model.undo();

        showTab(window, "Arrange");
        clickTool(window, toolOf(window, "arrange.scale"));
        compare(view.arrangeTool, 2);
        type("Z", "10");
        fuzzyCompare(model.selectionSize[0], 10, 1e-9);
        mouseClick(findChild(bar, "proportionalBox"));
        type("Z", "30");
        fuzzyCompare(model.selectionSize[2], 30, 1e-9);
        fuzzyCompare(model.selectionSize[0], 10, 1e-9);
        findChild(bar, "scaleUnitBox").currentIndex = 1;
        type("X", "50");
        fuzzyCompare(model.selectionSize[0], 5, 1e-9);
        // Of no use, so the old number comes back.
        const steps = model.undoName;
        compare(type("X", "0").text, "100.0");
        compare(type("X", "-").text, "100.0");
        fuzzyCompare(model.selectionSize[0], 5, 1e-9);
        compare(model.undoName, steps);
    }

    function test_arrows_in_the_object_list_do_not_move_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        model.addBox();
        model.addBox();
        const list = findChild(window, "objectList");
        window.requestActivate();
        tryVerify(() => window.active);
        list.forceActiveFocus();
        const before = Array.from(model.selectionPosition);
        const row = list.currentIndex;
        keyClick(Qt.Key_Down);
        verify(list.currentIndex !== row);
        compare(model.undoName, "Add Box");
        compare(Array.from(model.selectionPosition), before);
    }

    function test_shows_and_takes_inches() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const bar = findChild(window, "transformBar");
        view.document.addBox();
        UserSettings.units = 1;
        const field = findChild(bar, "numberX");
        compare(field.text, "5.039");
        verify(findChild(window, "statusText").text.includes("10.0787 × 10.0787 in"));
        window.requestActivate();
        tryVerify(() => window.active);
        field.forceActiveFocus();
        field.selectAll();
        keyClick("2");
        keyClick(Qt.Key_Return);
        fuzzyCompare(view.document.selectionPosition[0], 50.8, 1e-9);
        UserSettings.units = 0;
        compare(field.text, "50.80");
    }

    function test_the_bar_chooses_pivot_and_axes() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const bar = findChild(window, "transformBar");
        const model = view.document;
        model.addBox();
        const pivotBox = findChild(bar, "pivotBox");
        verify(!pivotBox.visible);
        view.trigger("arrange.scale");
        verify(pivotBox.visible);
        // It must fit into the smallest window.
        window.width = window.minimumWidth;
        tryVerify(() => bar.x >= 0 && bar.x + bar.width <= view.width);
        pivotBox.activated(2);
        compare(view.picking, 2);
        compare(pivotBox.currentIndex, 0);
        verify(findChild(window, "dragLabel").text.includes("point"));
        pivotBox.activated(1);
        compare(model.pivot, 1);
        compare(view.picking, 0);
        findChild(bar, "axesBox").activated(1);
        verify(model.usesObjectAxes);
    }

    function test_a_box_chooses_the_kind_of_painting() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const pane = findChild(window, "paintingPane");
        verify(!pane.visible);
        view.document.open(Qt.resolvedUrl("../data/supported.3mf"));
        tryCompare(pane, "visible", true);
        const box = findChild(pane, "paintLayerBox");
        compare(box.displayText, "Colors");
        verify(!findChild(pane, "paintedHere").visible);
        keyClick("p");
        compare(view.paintLayer, 1);
        compare(box.displayText, "Supports");
        verify(findChild(pane, "paintedHere").visible && findChild(pane, "paintedNotHere").visible);
        box.activated(0);
        compare(view.paintLayer, 0);
        compare(box.currentIndex, 0);
    }

    // A box from x = `closed` to `open`, without the side there.
    function openBoxStl(closed, open) {
        const at = (x, corner) => `${x} ${[0, 10, 10, 0][corner % 4]} ${[0, 0, 10, 10][corner % 4]}`;
        const triangles = [[at(closed, 0), at(closed, 2), at(closed, 1)], [at(closed, 0), at(closed, 3), at(closed, 2)]];
        for (let i = 0; i < 4; ++i)
            triangles.push([at(closed, i), at(closed, i + 1), at(open, i + 1)], [at(closed, i), at(open, i + 1), at(open, i)]);
        const facets = triangles.map(corners => {
            const ordered = open > closed ? corners : [corners[0], corners[2], corners[1]];
            return `facet normal 0 0 0\nouter loop\n${ordered.map(corner => "vertex " + corner).join("\n")}\nendloop\nendfacet`;
        });
        return `solid a\n${facets.join("\n")}\nendsolid a\n`;
    }

    function test_openings_are_paired_by_clicking_them() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const files = [testFiles.url("left.stl"), testFiles.url("right.stl")];
        testFiles.write(files[0], openBoxStl(0, 10));
        testFiles.write(files[1], openBoxStl(24, 14));
        model.add(files, Qt.point(100, 100));
        tryCompare(model, "objectCount", 2);
        view.trigger("select.all");
        // They are placed beside each other.
        fuzzyCompare(model.selectionSize[0], 25, 0.01);
        view.trigger("view.top");
        view.trigger("view.zoom_to_fit");
        const tool = findChild(window, "solidTool") as SolidTool;
        view.trigger("edit.join");
        tryVerify(() => !tool.isWorking);
        verify(!tool.canApply);
        verify(tool.joinsOpenings);
        const problem = tool.problem;
        compare(tool.hint, problem);

        // Looks for the edge nearest to the middle on each side.
        const clickBeside = direction => {
            const before = tool.hint;
            for (let x = 0; x < view.width / 2; x += 4) {
                mouseClick(view, view.width / 2 + direction * x, view.height / 2);
                if (tool.hint !== before || tool.isWorking)
                    return;
            }
            fail("nothing there");
        };
        clickBeside(-1);
        verify(tool.hint !== problem);
        verify(!tool.pairsByHand);
        clickBeside(1);
        verify(tool.pairsByHand);
        tryVerify(() => tool.canApply);
        verify(tool.note.includes("1"), tool.note);
        const button = findChild(window, "pairAutomaticallyButton") as Item;
        verify(button.visible);
        verify(waitForPolish(window));
        mouseClick(button);
        verify(!tool.pairsByHand);
        tryVerify(() => !tool.isWorking);
        verify(!tool.canApply);
        verify(!button.visible);

        clickBeside(-1);
        clickBeside(1);
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.objectCount, 1);
        compare(model.undoName, "Join Touching");
        // Those of both, and two for each side between them.
        compare(model.triangleCount, 28);
    }

    function test_the_bar_for_combining_replaces_the_one_for_moving() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const model = view.document;
        const tool = findChild(window, "solidTool") as SolidTool;
        const bar = findChild(window, "solidToolBar");
        const menu = findChild(window, "combineMenu");
        view.trigger("insert.box");
        const itemOf = id => Array.from({
                length: menu.count
            }, (unused, i) => menu.itemAt(i)).find(item => item.actionId === id);
        verify(!itemOf("edit.subtract").enabled && itemOf("edit.subtract_from_all").enabled);
        view.trigger("insert.tube");
        view.trigger("select.all");
        verify(itemOf("edit.subtract").enabled);
        verify(!bar.visible);
        view.trigger("edit.subtract");
        verify(bar.visible && !findChild(window, "transformBar").visible);
        const text = findChild(bar, "solidToolText");
        const names = [tool.baseName, tool.otherNames[0]];
        compare(text.text, "Cut " + names[0] + " with " + names[1]);
        // They stand beside each other.
        tryVerify(() => findChild(bar, "solidToolProblem").text.includes(names[0]));
        verify(!findChild(bar, "solidToolApply").enabled);
        mouseClick(findChild(bar, "swapButton"));
        compare(text.text, "Cut " + names[1] + " with " + names[0]);
        window.width = window.minimumWidth;
        tryVerify(() => bar.x >= 0 && bar.x + bar.width <= view.width);

        view.trigger("edit.split");
        tryVerify(() => bar.x >= 0 && bar.x + bar.width <= view.width);
        tryVerify(() => findChild(bar, "solidToolApply").enabled);
        window.requestActivate();
        tryVerify(() => window.active);
        const position = findChild(bar, "planePosition");
        position.forceActiveFocus();
        // This would delete the objects if the key went to the view.
        keyClick(Qt.Key_Delete);
        keyClick("4");
        keyClick(Qt.Key_Return);
        compare(tool.planePosition.toFixed(3), "4.000");
        keyClick(Qt.Key_Escape);
        verify(view.activeFocus);
        tryVerify(() => findChild(bar, "solidToolApply").enabled);
        mouseClick(findChild(bar, "solidToolApply"));
        compare(model.objectCount, 4);
        verify(!bar.visible);
    }

    function test_the_panel_changes_the_selected_primitive() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const model = view.document;
        const panel = findChild(window, "primitivePanel");
        verify(!panel.visible);
        view.trigger("insert.tube");
        verify(panel.visible);
        const wall = findChild(panel, "primitiveWall");
        const sides = findChild(panel, "primitiveSides");
        verify(wall.visible && sides.visible);
        compare(wall.text, "3.00");
        compare(sides.text, "64");

        window.requestActivate();
        tryVerify(() => window.active);
        wall.forceActiveFocus();
        keyClick("5");
        keyClick(Qt.Key_Return);
        compare(model.primitiveWall, 5);
        compare(model.undoName, "Change Tube");
        sides.forceActiveFocus();
        // This would delete the object if the key went to the view.
        keyClick(Qt.Key_Delete);
        keyClick("8");
        keyClick(Qt.Key_Return);
        compare(model.objectCount, 1);
        compare(model.primitiveSides, 8);
        compare(model.triangleCount, 64);
        keyClick(Qt.Key_Escape);
        verify(view.activeFocus);

        view.trigger("insert.pyramid");
        verify(panel.visible && !wall.visible && !sides.visible);
        view.trigger("select.all");
        verify(!panel.visible);
    }

    function test_a_hole_pasted_by_itself_is_saved_as_an_object() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const model = view.document;
        const list = findChild(window, "objectList") as ListView;
        const dialog = findChild(window, "saveNotesDialog") as SaveNotesDialog;
        const file = testFiles.url("pasted_hole.3mf");
        watch(model);
        openedSpy.target = model;
        const saveAndOpen = () => {
            savedSpy.clear();
            model.saveAs(file);
            // It may first say what is lost.
            tryVerify(() => dialog.opened || savedSpy.count === 1);
            if (dialog.opened)
                dialog.accept();
            tryCompare(savedSpy, "count", 1);
            tryCompare(dialog, "visible", false);
            openedSpy.clear();
            model.open(file);
            tryCompare(openedSpy, "count", 1);
        };
        openedSpy.clear();
        model.open(Qt.resolvedUrl("../data/two_plates.3mf"));
        tryCompare(openedSpy, "count", 1);
        view.trigger("select.all");
        view.trigger("insert.hole_box");
        saveAndOpen();
        const holes = () => {
            verify(waitForPolish(window));
            return Array.from({
                length: list.count
            }, (_, row) => row).filter(row => list.itemAtIndex(row).detail === "Hole (negative part)");
        };
        tryVerify(() => holes().length === 1);
        const rows = list.count;
        mouseClick(list.itemAtIndex(holes()[0]));
        view.trigger("edit.copy");
        view.trigger("select.clear");
        view.trigger("edit.paste");
        tryCompare(list, "count", rows + 1);
        saveAndOpen();
        tryCompare(list, "count", rows + 1);
        compare(holes().length, 1);
        // The new object is the only one without a hole.
        const solid = Array.from({
            length: list.count
        }, (_, row) => row).filter(row => {
            model.clearSelection();
            mouseClick(list.itemAtIndex(row));
            return model.selectedCount === 1 && !model.hasHoles;
        });
        compare(solid.length, 1);
    }

    function test_objects_are_arranged_on_plates() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const list = findChild(window, "objectList") as ListView;
        const notice = findChild(window, "noticeBar");
        const plateMenu = findChild(window, "plateMenu");
        view.trigger("insert.box");
        model.scaleSelection(0, 10, false);
        view.trigger("edit.duplicate");
        compare(model.plateCount, 1);
        view.trigger("select.clear");
        // Each is 200 mm wide, so one below the other.
        keyClick(Qt.Key_A);
        compare(model.plateCount, 1);
        compare(model.undoName, "Auto-Arrange");
        view.trigger("select.all");
        model.scaleSelection(1, 10, false);
        view.trigger("arrange.on_plates");
        compare(model.plateCount, 2);
        compare(plateMenu.count, 2);
        const marked = () => Array.from({
                length: list.count
            }, (_, row) => list.itemAtIndex(row)).filter(row => row?.isFaulty).map(row => row.detail);
        verify(waitForPolish(window));
        compare(marked(), []);
        compare(notice.text, "");

        // Another plate than its own.
        mouseClick(list.itemAtIndex(1));
        compare(model.selectedCount, 1);
        plateMenu.itemAt(1).triggered();
        compare(model.undoName, "Move to Plate 2");
        verify(waitForPolish(window));
        compare(list.itemAtIndex(1).name, "Plate 2");
        // Dragging it back over the first makes it belong to that again.
        model.moveSelectionTo(0, model.selectionPosition[0] - 1.2 * model.plateSize.width);
        verify(waitForPolish(window));
        compare(list.itemAtIndex(2).name, "Plate 2");

        model.scaleSelection(0, 2, false);
        view.trigger("arrange.on_plates");
        verify(notice.text.startsWith("There is no room on a plate for: “"), notice.text);
        verify(waitForPolish(window));
        compare(marked(), ["Outside the plate"]);
        view.trigger("arrange.add_plate");
        compare(model.plateCount, 3);
        model.undo();
        compare(model.plateCount, 2);
        compare(plateMenu.count, 2);
    }

    function test_plates_are_renamed_selected_and_deleted() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const model = view.document;
        const list = findChild(window, "objectList") as ListView;
        const notice = findChild(window, "noticeBar");
        const deleteMenu = findChild(window, "deletePlateMenu");
        const status = findChild(window, "statusText");
        view.trigger("insert.box");
        tryVerify(() => status.text.endsWith("Used: 1 %"), 5000, status.text);
        view.trigger("arrange.add_plate");
        view.trigger("edit.duplicate");
        model.moveSelectionToPlate(1);
        view.trigger("select.clear");
        verify(waitForPolish(window));
        compare(list.count, 4);
        compare(list.itemAtIndex(2).name, "Plate 2");
        tryCompare(list.itemAtIndex(2), "detail", "Used: 1 %");

        // Everything on it.
        mouseClick(list.itemAtIndex(2));
        compare(model.selectedCount, 1);
        verify(list.itemAtIndex(3).selected);
        verify(!list.itemAtIndex(1).selected);

        mouseDoubleClickSequence(list.itemAtIndex(2));
        verify(waitForPolish(window));
        keyClick(Qt.Key_B);
        keyClick(Qt.Key_Return);
        compare(model.undoName, "Rename Plate");
        verify(waitForPolish(window));
        compare(list.itemAtIndex(2).name, "Plate 2: b");
        compare(view.plateLabels[1], "Plate 2: b");

        // Not with something locked on it.
        const lock = findChild(list.itemAtIndex(3), "lockButton");
        lock.clicked();
        compare(deleteMenu.count, 2);
        deleteMenu.itemAt(1).triggered();
        compare(model.plateCount, 2);
        verify(notice.text.startsWith("Plate 2 wasn't deleted"), notice.text);
        model.undo();

        verify(waitForPolish(window));
        const plate = list.itemAtIndex(0);
        mouseMove(plate);
        const button = findChild(plate, "deletePlateButton");
        tryCompare(button, "visible", true);
        mouseClick(button);
        compare(model.undoName, "Delete Plate");
        compare(model.plateCount, 1);
        compare(model.objectCount, 1);
        compare(view.plateLabels[0].split(" · ")[0], "Plate 1: b");
        model.undo();
        compare(model.plateCount, 2);
        compare(model.objectCount, 2);
    }

    function test_the_size_and_looks_of_plates_can_be_changed() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const model = view.document;
        const dialog = findChild(window, "plateDialog");
        const inDialog = name => findChild(dialog.contentItem, name);
        const enter = (field, text) => {
            field.forceActiveFocus();
            field.selectAll();
            for (const key of text)
                keyClick(key);
            keyClick(Qt.Key_Return);
        };
        window.windowActions["arrange.plate_settings"].trigger();
        tryCompare(dialog, "opened", true);
        compare(view.plateLabels, ["256 × 256 × 256 mm"]);
        const box = inDialog("plateBox");
        compare(box.currentIndex, 0);

        enter(inDialog("plateWidthField"), "300");
        compare(model.plateSize.width, 300);
        compare(model.undoName, "Change Plate");
        compare(box.displayText, "Own size");
        verify(!model.hasChanges);
        // Nothing that a printer could have, so the old size is shown again.
        enter(inDialog("plateWidthField"), "0");
        compare(model.plateSize.width, 300);
        tryCompare(inDialog("plateWidthField"), "text", (300).toLocaleString(Qt.locale(), "f", 2));

        inDialog("addAreaButton").clicked();
        verify(waitForPolish(window));
        const area = inDialog("areaRow0");
        verify(area);
        enter(findChild(area, "areaWidthField"), "50");
        compare(area.place.width, 50);

        inDialog("plateNameField").text = "Mine";
        inDialog("savePlateSizeButton").clicked();
        compare(box.displayText, "Mine");
        inDialog("useAsDefaultButton").clicked();
        findChild(area, "removeAreaButton").clicked();
        compare(box.displayText, "Own size");

        const looks = view.plateLabels.length;
        inDialog("showSizeBox").click();
        compare(view.plateLabels, [""]);
        enter(inDialog("plateMarginField"), "2");
        enter(inDialog("plateMarginField"), "500");
        compare(UserSettings.unitMillimeters, 1);
        dialog.close();
        tryCompare(dialog, "visible", false);

        // The plate that was chosen for new documents.
        model.clear();
        compare(model.plateSize.width, 300);
        compare(box.displayText, "Mine");
        inDialog("removePlateSizeButton").clicked();
        compare(box.displayText, "Own size");

        // All settings are those of the next test too.
        inDialog("showSizeBox").click();
        box.activated(0);
        inDialog("useAsDefaultButton").clicked();
        // While the dialog is closed, the keys would be shortcuts of the window.
        dialog.open();
        tryCompare(dialog, "opened", true);
        enter(inDialog("plateMarginField"), "5");
        verify(!UserSettings.orthographic);
        compare(looks, 1);
    }

    function test_a_project_keeps_the_plate_of_its_printer() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const dialog = findChild(window, "plateDialog");
        model.open(Qt.resolvedUrl("../data/two_plates.3mf"));
        tryVerify(() => model.objectCount > 0);
        const width = model.plateSize.width;
        dialog.open();
        tryCompare(dialog, "opened", true);
        const box = findChild(dialog.contentItem, "plateBox");
        const button = findChild(dialog.contentItem, "showPrinterButton");
        verify(!button.visible);
        const other = (box.currentIndex + 5) % box.count;
        box.activated(other);
        verify(model.plateSize.width !== width);
        verify(!model.hasChanges);
        verify(button.visible);
        button.clicked();
        compare(model.plateSize.width, width);
    }

    function test_a_hole_is_in_the_list_and_is_saved() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const model = view.document;
        const tool = findChild(window, "solidTool") as SolidTool;
        const list = findChild(window, "objectList") as ListView;
        const button = findChild(window, "cutHolesButton");
        const menu = findChild(window, "holeMenu");
        verify(!menu.enabled);
        view.trigger("insert.box");
        verify(menu.enabled && !button.visible);
        view.trigger("insert.hole_cylinder");
        tryCompare(list, "count", 3);
        verify(waitForPolish(window));
        verify(findChild(window, "primitivePanel").visible);
        const selected = () => [0, 1, 2].filter(row => list.itemAtIndex(row).selected);
        compare(selected(), [2]);
        compare(list.itemAtIndex(2).detail, "Hole (negative part)");
        verify(button.visible);
        compare(button.text, "Cut This Hole");
        verify(waitForPolish(window));
        mouseClick(list.itemAtIndex(0));
        compare(selected(), [0, 1, 2]);
        compare(button.text, "Cut Holes");
        mouseClick(list.itemAtIndex(2));
        compare(selected(), [2]);

        // Other programs wouldn't find it.
        const dialog = findChild(window, "saveNotesDialog") as SaveNotesDialog;
        const file = testFiles.url("hole.3mf");
        watch(model);
        model.saveAs(file);
        tryCompare(dialog, "opened", true);
        compare(dialog.notes.length, 1);
        verify(dialog.notes[0].includes("Cut Holes"));
        dialog.accept();
        tryCompare(savedSpy, "count", 1);
        tryCompare(dialog, "visible", false);
        openedSpy.target = model;
        openedSpy.clear();
        model.open(file);
        tryCompare(openedSpy, "count", 1);
        tryCompare(list, "count", 3);
        verify(waitForPolish(window));
        mouseClick(list.itemAtIndex(2));
        compare(model.primitiveShape, 1);

        verify(waitForPolish(window));
        mouseClick(button);
        verify(findChild(window, "solidToolBar").visible);
        tryVerify(() => tool.canApply);
        tool.apply();
        tryCompare(list, "count", 1);
        verify(!button.visible);
    }

    // Two boxes, of which the second is selected, and their list.
    function twoBoxes() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        view.trigger("insert.box");
        view.trigger("insert.cylinder");
        window.requestActivate();
        tryCompare(window, "active", true);
        const list = findChild(window, "objectList") as ListView;
        tryCompare(list, "count", 2);
        waitForRendering(list);
        return [window, view, list];
    }

    function namesIn(list) {
        return [0, 1].map(row => list.itemAtIndex(row).name);
    }

    function test_a_key_inverts_the_selection() {
        const [window, view, list] = twoBoxes();
        const selected = () => [0, 1].map(row => list.itemAtIndex(row).selected);
        compare(selected(), [false, true]);
        keyClick(Qt.Key_I, Qt.ControlModifier);
        tryVerify(() => selected()[0] && !selected()[1]);
        verify(!view.document.isIsolated);
        keyClick(Qt.Key_I, Qt.ControlModifier);
        tryVerify(() => !selected()[0] && selected()[1]);
    }

    function test_objects_are_renamed_in_the_list() {
        const [window, view, list] = twoBoxes();
        keyClick(Qt.Key_F2);
        let field = findChild(list.itemAtIndex(1), "nameField");
        verify(field);
        compare(field.text, "Cylinder");
        // These keys are for typing now.
        keyClick(Qt.Key_H);
        keyClick(Qt.Key_Delete);
        keyClick(Qt.Key_I);
        keyClick(Qt.Key_Return);
        compare(view.document.objectCount, 2);
        compare(namesIn(list), ["Box", "hi"]);
        compare(view.document.undoName, "Rename");

        mouseDoubleClickSequence(list.itemAtIndex(0), 40, 10);
        field = findChild(list.itemAtIndex(0), "nameField");
        tryCompare(field, "activeFocus", true);
        keyClick(Qt.Key_X);
        keyClick(Qt.Key_Escape);
        compare(namesIn(list), ["Box", "hi"]);
        compare(list.renamedRow, -1);
    }

    function test_the_order_in_the_list_can_be_changed() {
        const [window, view, list] = twoBoxes();
        keyClick(Qt.Key_Up, Qt.AltModifier);
        compare(namesIn(list), ["Cylinder", "Box"]);
        compare(view.document.undoName, "Change Order");
        keyClick(Qt.Key_Down, Qt.AltModifier);
        compare(namesIn(list), ["Box", "Cylinder"]);
        // At the end already.
        keyClick(Qt.Key_Down, Qt.AltModifier);
        compare(namesIn(list), ["Box", "Cylinder"]);

        const row = list.itemAtIndex(0);
        mousePress(row, 40, 10);
        for (let y = 10; y <= row.height + 15; y += 5)
            mouseMove(row, 40, y);
        compare(list.dropRow, 1);
        mouseRelease(row, 40, row.height + 15);
        compare(namesIn(list), ["Cylinder", "Box"]);
        compare(list.dropRow, -1);
    }

    function test_the_list_hides_and_locks() {
        const [window, view, list] = twoBoxes();
        const row = list.itemAtIndex(0);
        mouseClick(findChild(row, "eyeButton"));
        verify(view.document.hasHidden);
        verify(!row.isShown);
        mouseClick(row, 40, 10);
        compare(view.document.selectedCount, 0);
        mouseClick(findChild(row, "eyeButton"));
        verify(!view.document.hasHidden);
        mouseClick(row, 40, 10);
        compare(view.document.selectedCount, 1);
        mouseClick(findChild(row, "lockButton"));
        verify(row.isLocked);
        compare(view.document.selectedCount, 0);
        verify(row.Accessible.name.includes("Locked"));
        mouseClick(findChild(row, "lockButton"));
        verify(!view.document.hasLocked);
    }

    function test_the_list_has_pictures_of_the_objects() {
        const [window, view, list] = twoBoxes();
        view.trigger("select.clear");
        mouseMove(view, 5, 5);
        // The colors of some of its pixels.
        const looksOf = row => {
            const picture = findChild(list.itemAtIndex(row), "picture");
            const image = grabImage(window.contentItem.parent);
            const start = picture.mapToItem(window.contentItem.parent, 0, 0);
            const colors = [];
            for (let y = 2; y < picture.height; y += 4) {
                for (let x = 2; x < picture.width; x += 4)
                    colors.push(image.pixel(start.x + x, start.y + y));
            }
            return colors.join();
        };
        tryVerify(() => [0, 1].every(row => !findChild(list.itemAtIndex(row), "picture").isEmpty));
        tryVerify(() => looksOf(0) !== looksOf(1));
        const [box, cylinder] = [looksOf(0), looksOf(1)];

        // It changes with the object, and only then.
        list.model.activate(1, "select.click");
        compare(view.document.selectedCount, 1);
        view.document.scaleSelection(2, 4, false);
        view.trigger("select.clear");
        tryVerify(() => looksOf(1) !== cylinder);
        compare(looksOf(0), box);
        view.document.undo();
        view.trigger("select.clear");
        tryVerify(() => looksOf(1) === cylinder);
    }

    function test_the_list_can_be_only_pictures() {
        const [window, view, list] = twoBoxes();
        const edge = findChild(window, "listEdge");
        const wide = view.width;
        const row = list.itemAtIndex(0);
        const markOf = name => findChild(row, name);
        verify(!markOf("hiddenMark").visible);

        // Drags the edge to the right.
        mousePress(edge, 4, 200);
        mouseMove(window.contentItem, window.contentItem.width - 80, 300);
        mouseRelease(window.contentItem, window.contentItem.width - 80, 300);
        compare(UserSettings.listWidth, 0);
        view.trigger("select.clear");
        tryVerify(() => view.width > wide + 150);
        verify(waitForPolish(window));
        verify(list.width < 80);
        verify(row.width === list.width);

        // Everything is said on the pictures, and in words.
        list.model.setShown(0, false);
        verify(markOf("hiddenMark").visible);
        verify(!markOf("lockedMark").visible);
        list.model.setLocked(0, true);
        verify(markOf("lockedMark").visible);
        verify(!markOf("repairMark").visible);
        verify(!markOf("outsideMark").visible);
        compare(findChild(row, "helpTip").name, "Box\nHidden · Locked");
        mouseClick(list.itemAtIndex(1));
        compare(view.document.selectedCount, 1);
        view.document.moveSelectionTo(0, -60);
        verify(findChild(list.itemAtIndex(1), "outsideMark").visible);
        // The properties of the shape are on a card that doesn't change the view.
        const properties = findChild(window, "primitivePanel");
        compare(view.width, window.width - list.width);
        verify(properties.visible);
        tryVerify(() => properties.width > 200);
        const fold = findChild(window, "foldButton");
        verify(waitForPolish(window));
        mouseClick(fold);
        verify(!properties.visible);
        verify(fold.text.endsWith("Shape"));
        mouseClick(fold);
        verify(properties.visible);

        // A name needs its place while it is typed.
        mouseDoubleClickSequence(list.itemAtIndex(1));
        verify(waitForPolish(window));
        verify(list.width > 200);
        keyClick(Qt.Key_Escape);
        verify(waitForPolish(window));
        verify(list.width < 80);
    }

    function test_faults_are_on_a_small_card_beside_a_narrow_list() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        UserSettings.listWidth = 0;
        model.open(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        const list = findChild(window, "objectList");
        tryCompare(list, "count", 2);
        const width = view.width;
        const card = findChild(window, "propertiesPane");
        verify(!card.visible);
        tryVerify(() => list.itemAtIndex(0)?.isFaulty ?? false);
        list.model.activate(0, "select.click");
        tryVerify(() => card.visible);
        verify(waitForPolish(window));

        // One line, and the view stays as it was.
        const faults = findChild(window, "faultList");
        const repair = findChild(window, "cardRepairButton");
        compare(view.width, width);
        verify(card.height < 50, card.height);
        verify(!faults.visible && repair.visible);
        const place = card.mapToItem(view, 0, 0);
        verify(place.x > view.width / 2 && place.x + card.width <= view.width);
        const fold = findChild(window, "foldButton");
        verify(fold.text.endsWith("1 fault"), fold.text);
        mouseClick(fold);
        verify(faults.visible);
        compare(view.width, width);
        verify(waitForPolish(window));
        verify(card.height > 50);

        // A click on it doesn't go to the view.
        compare(model.selectedCount, 1);
        mouseClick(card, 6, card.height - 3);
        compare(model.selectedCount, 1);
        // With names, they are below the list as before.
        UserSettings.listWidth = 280;
        verify(waitForPolish(window));
        compare(card.mapToItem(list, 0, 0).x, 0);
        verify(!repair.visible);

        // Without the list, the button repairs as well, and the card goes with the last fault.
        mouseClick(toolOf(window, "view.show_object_list"));
        tryVerify(() => repair.visible);
        verify(waitForPolish(window));
        mouseClick(repair);
        tryVerify(() => findChild(window, "repairBar").visible);
        tryVerify(() => !card.visible);
    }

    function test_the_keyboard_changes_the_width_of_the_list() {
        const [window, view, list] = twoBoxes();
        const edge = findChild(window, "listEdge");
        const x = view.document.selectionPosition[0];
        edge.forceActiveFocus();
        compare(UserSettings.listWidth, 280);
        keyClick(Qt.Key_Left);
        compare(UserSettings.listWidth, 300);
        verify(waitForPolish(window));
        compare(list.width, 300);
        for (let i = 0; i < 4; ++i)
            keyClick(Qt.Key_Right);
        compare(UserSettings.listWidth, 0);
        keyClick(Qt.Key_Right);
        compare(UserSettings.listWidth, 0);
        keyClick(Qt.Key_Left);
        compare(UserSettings.listWidth, 240);
        // The keys belong to the edge.
        compare(view.document.selectionPosition[0], x);
        mouseDoubleClickSequence(edge, 4, 200);
        compare(UserSettings.listWidth, 0);
        verify(waitForPolish(window));
        mouseDoubleClickSequence(edge, 4, 200);
        compare(UserSettings.listWidth, 280);
    }

    function test_hiding_is_no_change_to_the_file() {
        const [window, view, list] = twoBoxes();
        const model = view.document;
        watch(model);
        model.saveAs(testFiles.url("hidden.3mf"));
        tryCompare(savedSpy, "count", 1);
        verify(!model.hasChanges);
        view.trigger("view.hide");
        verify(!model.hasChanges);
        view.trigger("view.show_all");
        view.trigger("edit.move_up");
        model.selectAll();
        view.trigger("edit.group");
        verify(model.hasChanges);
    }

    function test_the_bar_aligns_several_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const bar = findChild(window, "transformBar");
        const button = findChild(bar, "alignButton");
        view.trigger("insert.box");
        verify(!button.visible);
        verify(!findChild(window, "alignMenu").enabled);
        view.trigger("insert.box");
        view.trigger("insert.box");
        view.trigger("select.all");
        verify(button.visible);
        verify(findChild(window, "alignMenu").enabled);
        // The bar has the most to show while turning.
        view.trigger("arrange.rotate");
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(button);
        const menu = findChild(bar, "alignButtonMenu");
        tryCompare(menu, "opened", true);
        waitForItemPolished(menu.contentItem);
        mouseClick(menu.itemAt(0));
        compare(model.undoName, "Align");
        fuzzyCompare(model.selectionSize[0], 20, 0.01);
    }

    function test_places_an_object_against_another() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const bar = findChild(window, "placeBar");
        const tool = findChild(window, "placeTool");
        const item = findChild(window, "placeAgainstItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        view.trigger("insert.box");
        verify(item.enabled);
        const transformBar = findChild(window, "transformBar");
        verify(transformBar.visible);
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_T);
        verify(tool.isActive && item.checked);
        verify(bar.visible && !transformBar.visible);
        view.trigger("view.top");
        const middle = view.height / 2;
        mouseClick(view, view.width / 2 - 100, middle);
        tryCompare(tool, "step", 1);
        mouseClick(view, view.width / 2 + 100, middle);
        tryCompare(tool, "step", 2);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "placeApply"));
        compare(model.undoName, "Place Against");
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive && transformBar.visible);
    }

    function test_makes_screw_holes() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const bar = findChild(window, "screwBar");
        const tool = findChild(window, "screwTool");
        const item = findChild(window, "screwHoleItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        view.trigger("arrange.place_against");
        view.trigger("insert.screw_hole");
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "placeTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        view.trigger("view.top");
        mouseClick(view, view.width / 2, view.height / 2);
        tryVerify(() => tool.hasPlace);
        // All numbers are there.
        tool.kind = 4;
        tool.end = 2;
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "screwApply"));
        compare(model.undoName, "Add Screw Hole");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
    }

    function test_colors_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "colorBar");
        const tool = findChild(window, "colorTool");
        const item = findChild(window, "colorItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        view.trigger("edit.move_face");
        showTab(window, "Paint");
        clickTool(window, toolOf(window, "edit.color"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "faceTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "color5"));
        mouseClick(findChild(bar, "colorSelection"));
        compare(view.document.undoName, "Color Object");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive && !bar.visible);
        compare(view.document.selectedCount, 1);
    }

    function test_paints_with_a_brush_from_the_toolbar() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "colorBar");
        const tool = findChild(window, "colorTool");
        view.trigger("insert.box");
        view.trigger("select.clear");
        showTab(window, "Paint");
        clickTool(window, toolOf(window, "edit.paint_brush"));
        verify(tool.isActive && findChild(window, "paintBrushItem").checked);
        verify(!findChild(window, "colorItem").checked);
        waitForItemPolished(bar);
        verify(bar.visible && bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        const size = tool.brushSize;
        keyClick(Qt.Key_BracketRight);
        verify(tool.brushSize > size);
        keyClick(Qt.Key_BracketLeft);
        fuzzyCompare(tool.brushSize, size, 1e-6);
        mouseClick(view, view.width / 2, view.height / 2);
        tryCompare(view.document, "undoName", "Paint");
        // The other tool goes on with the same colors.
        clickTool(window, toolOf(window, "edit.color"));
        tryVerify(() => !findChild(window, "paintBrushItem").checked);
    }

    function test_selects_faces_and_colors_them() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "faceSelectBar");
        const tool = findChild(window, "faceSelectTool");
        view.trigger("insert.box");
        view.trigger("edit.color");
        showTab(window, "Paint");
        clickTool(window, toolOf(window, "select.faces"));
        verify(tool.isActive && findChild(window, "selectFacesItem").checked);
        verify(!findChild(window, "colorTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        view.trigger("view.top");
        mouseClick(view, view.width / 2, view.height / 2);
        tryCompare(tool, "count", 2);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "faceColor3"));
        compare(view.document.undoName, "Color Faces");
        compare(tool.count, 2);
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        compare(tool.count, 0);
        verify(tool.isActive);
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive && !bar.visible);
        compare(view.document.selectedCount, 1);
    }

    function test_subtracts_from_all() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const bar = findChild(window, "solidToolBar");
        for (const height of [0, 30]) {
            view.trigger("insert.box");
            model.moveSelectionTo(0, 100);
            model.moveSelectionTo(1, 100);
            model.moveSelectionTo(2, height);
        }
        view.trigger("insert.cylinder");
        model.setPrimitiveSize(2, 60);
        model.moveSelectionTo(0, 110);
        model.moveSelectionTo(1, 110);
        model.moveSelectionTo(2, 0);
        showTab(window, "Combine");
        clickTool(window, toolOf(window, "edit.subtract_from_all"));
        verify(bar.visible && findChild(bar, "keepsOthersBox").visible);
        verify(!findChild(bar, "swapButton").visible && !findChild(bar, "makesHolesBox").visible);
        compare(findChild(bar, "solidToolText").text, "Take Cylinder away from all others");
        const apply = findChild(bar, "solidToolApply");
        tryVerify(() => apply.enabled);
        const hint = findChild(bar, "solidToolProblem").text;
        verify(hint.startsWith("Objects that will be cut: Box"), hint);
        waitForItemPolished(bar);
        verify(bar.width <= view.width);
        mouseClick(apply);
        compare(model.undoName, "Subtract from All");
        compare(model.objectCount, 2);
        compare(model.selectedCount, 2);
    }

    function test_moves_a_face() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "faceBar");
        const tool = findChild(window, "faceTool");
        const item = findChild(window, "moveFaceItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        view.trigger("insert.screw_hole");
        view.trigger("edit.move_face");
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "screwTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        view.trigger("view.top");
        mouseClick(view, view.width / 2, view.height / 2);
        tryVerify(() => tool.hasFace);
        tool.distance = -5;
        tryVerify(() => tool.canApply);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "faceApply"));
        compare(view.document.undoName, "Move Face");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
    }

    function test_hollows_an_object() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "hollowBar");
        const tool = findChild(window, "hollowTool");
        const item = findChild(window, "hollowItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        view.trigger("edit.move_face");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.hollow"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "faceTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        tryVerify(() => tool.canApply);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "hollowApply"));
        compare(view.document.undoName, "Hollow");
        verify(!bar.visible);
        view.trigger("edit.hollow");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
        compare(view.document.selectedCount, 1);
    }

    function test_simplifies_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "simplifyBar");
        const tool = findChild(window, "simplifyTool");
        const item = findChild(window, "simplifyItem");
        verify(!item.enabled);
        view.trigger("insert.sphere");
        view.trigger("insert.sphere");
        view.document.selectAll();
        verify(item.enabled);
        view.trigger("edit.hollow");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.simplify"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "hollowTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        tool.change = 0.5;
        tryVerify(() => tool.canApply);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "simplifyApply"));
        compare(view.document.undoName, "Simplify");
        verify(!bar.visible);
        view.trigger("edit.simplify");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
        compare(view.document.selectedCount, 2);
    }

    function test_smooths_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "smoothBar");
        const tool = findChild(window, "smoothTool");
        const item = findChild(window, "smoothItem");
        verify(!item.enabled);
        view.trigger("insert.sphere");
        view.trigger("insert.sphere");
        view.document.selectAll();
        verify(item.enabled);
        view.trigger("edit.hollow");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.smooth"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "hollowTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        tryVerify(() => tool.canApply);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "smoothApply"));
        compare(view.document.undoName, "Smooth Surface");
        verify(!bar.visible);
        view.trigger("edit.smooth");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
        compare(view.document.selectedCount, 2);
    }

    function test_makes_threads() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "threadBar");
        const tool = findChild(window, "threadTool");
        const item = findChild(window, "threadItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        view.trigger("edit.round_edges");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.thread"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "edgeTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        view.trigger("view.top");
        waitForPolish(window);
        mouseClick(view, view.width / 2, view.height / 2);
        tryVerify(() => tool.canApply);
        waitForPolish(window);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "threadApply"));
        compare(view.document.undoName, "Add Thread");
        verify(bar.visible);
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive && !bar.visible);
        compare(view.document.selectedCount, 1);
    }

    function test_rounds_edges() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "edgeBar");
        const tool = findChild(window, "edgeTool");
        const item = findChild(window, "edgeItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        view.trigger("edit.move_face");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.round_edges"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "faceTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        waitForPolish(window);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "edgeAll"));
        tryVerify(() => tool.canApply);
        waitForPolish(window);
        mouseClick(findChild(bar, "edgeApply"));
        compare(view.document.undoName, "Round Edges");
        verify(bar.visible);
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive && !bar.visible);
        compare(view.document.selectedCount, 1);
    }

    function test_grows_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "offsetBar");
        const tool = findChild(window, "offsetTool");
        const item = findChild(window, "offsetItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        view.trigger("insert.box");
        view.document.selectAll();
        verify(item.enabled);
        view.trigger("edit.hollow");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.offset"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "hollowTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        tryVerify(() => tool.canApply);
        waitForPolish(window);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "offsetApply"));
        compare(view.document.undoName, "Grow");
        verify(!bar.visible);
        view.trigger("edit.offset");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
        compare(view.document.selectedCount, 2);
    }

    function test_thickens_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "thickenBar");
        const tool = findChild(window, "thickenTool");
        const item = findChild(window, "thickenItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        view.trigger("edit.hollow");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.thicken"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "hollowTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        tryVerify(() => tool.summary.includes("closed already"));
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive && !bar.visible);
        compare(view.document.selectedCount, 1);
    }

    function test_extrudes_objects_down() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const bar = findChild(window, "extrudeBar");
        const tool = findChild(window, "extrudeTool");
        const item = findChild(window, "extrudeItem");
        verify(!item.enabled);
        view.trigger("insert.sphere");
        view.trigger("insert.sphere");
        view.document.selectAll();
        verify(item.enabled);
        view.trigger("edit.hollow");
        showTab(window, "Modify");
        clickTool(window, toolOf(window, "edit.extrude_down"));
        verify(tool.isActive && item.checked);
        verify(!findChild(window, "hollowTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        tryVerify(() => tool.canApply);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "extrudeApply"));
        compare(view.document.undoName, "Extrude Down");
        verify(!bar.visible);
        view.trigger("edit.extrude_down");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
        compare(view.document.selectedCount, 2);
    }

    function test_makes_copies_of_a_hole_in_its_object() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const bar = findChild(window, "copiesBar");
        const tool = findChild(window, "copyTool");
        const item = findChild(window, "copiesItem");
        verify(!item.enabled);
        view.trigger("insert.box");
        verify(item.enabled);
        const x = model.selectionPosition[0];
        view.trigger("insert.hole_cylinder");
        model.moveSelectionTo(0, x + 6);
        view.trigger("edit.move_face");
        view.trigger("edit.copies");
        verify(tool.isActive && item.checked && tool.isPart);
        verify(!findChild(window, "faceTool").isActive);
        verify(bar.visible && !findChild(window, "transformBar").visible);
        // The usual middle is that of the object.
        tool.pattern = 1;
        fuzzyCompare(tool.radius, 6, 0.01);
        for (let pattern = 0; pattern < 3; ++pattern) {
            tool.pattern = pattern;
            waitForItemPolished(bar);
            verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        }
        mouseClick(findChild(bar, "copiesApply"));
        compare(model.undoName, "Mirrored Copy");
        model.selectAll();
        compare(model.selectedCount, 1);

        view.trigger("edit.copies");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
    }

    function test_works_on_a_plane() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const bar = findChild(window, "workPlaneBar");
        const sign = findChild(window, "workPlaneSign");
        const tool = findChild(window, "workPlaneTool");
        view.trigger("insert.box");
        verify(findChild(window, "zeroLabel").text.includes("plate"));
        view.trigger("view.work_plane");
        verify(tool.isActive && bar.visible && !sign.visible);
        view.trigger("view.front");
        mouseClick(view, view.width / 2, view.height / 2);
        tryVerify(() => tool.hasPlane);
        waitForItemPolished(bar);
        verify(bar.width <= view.width, `${bar.width} is wider than ${view.width}`);
        mouseClick(findChild(bar, "workPlaneDone"));
        verify(!tool.isActive && tool.hasPlane && sign.visible && !bar.visible);
        verify(findChild(window, "zeroLabel").text.includes("work plane"));
        // The new one stands on the front of the first.
        view.trigger("insert.cylinder");
        fuzzyCompare(model.selectionPosition[0], 0, 0.01);
        fuzzyCompare(model.selectionPosition[1], 0, 0.01);
        fuzzyCompare(model.selectionPosition[2], 0, 0.01);
        waitForItemPolished(sign);
        mouseClick(findChild(sign, "leaveWorkPlane"));
        verify(!tool.hasPlane && !sign.visible);
        model.clear();
        view.trigger("view.work_plane");
        tool.startOnGround();
        verify(model.hasWorkPlane);
        model.clear();
        verify(!model.hasWorkPlane && !tool.hasPlane);
    }

    function test_an_outline_is_drawn_raised_and_changed() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const tool = findChild(window, "outlineTool") as OutlineTool;
        const bar = findChild(window, "outlineBar");
        verify(waitForPolish(window));
        clickTool(window, toolOf(window, "insert.outline"));
        verify(tool.isActive && bar.visible);
        const x = view.width / 2;
        const y = view.height / 3;
        mouseClick(view, x - 50, y + 40);
        mouseClick(view, x + 50, y - 20);
        verify(tool.hasShapes);
        // Undo is about the drawing now.
        compare(model.undoName, "");
        verify(toolOf(window, "edit.undo").usable);
        keyClick(Qt.Key_Z, Qt.ControlModifier);
        verify(!tool.hasShapes && !toolOf(window, "edit.undo").usable);
        clickTool(window, toolOf(window, "edit.redo"));
        verify(tool.hasShapes);
        verify(waitForPolish(window));
        mouseClick(findChild(window, "outlineNext"));
        verify(waitForPolish(window));
        mouseClick(findChild(window, "outlineApply"));
        verify(!tool.isActive && !bar.visible);
        compare(model.objectCount, 1);
        verify(waitForPolish(window));
        const edit = findChild(window, "editOutlineButton");
        verify(edit.visible);
        mouseClick(edit);
        verify(tool.isActive && tool.isEditing);
        // Another tool ends it.
        view.trigger("view.measure");
        verify(!tool.isActive);
    }

    function test_text_is_typed_in_the_panel() {
        const window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const panel = findChild(window, "textPanel");
        const field = findChild(window, "textField");
        verify(!panel.visible);
        mouseClick(toolOf(window, "insert.box"));
        verify(waitForPolish(window));
        clickTool(window, toolOf(window, "insert.text"));
        verify(panel.visible);
        tryVerify(() => field.activeFocus);
        // The first letters replace what is there, and aren't shortcuts.
        keyClick(Qt.Key_G);
        keyClick(Qt.Key_O);
        compare(field.text, "go");
        compare(model.undoName, "Change Text");
        verify(!UserSettings.designMode);
        keyClick(Qt.Key_Escape);
        verify(!field.activeFocus);
        model.undo();
        compare(field.text, "Text");
        model.undo();
        compare(model.objectCount, 1);
        verify(!panel.visible);
        // On a face of the box.
        const tool = findChild(window, "textTool");
        view.trigger("view.top");
        view.trigger("insert.text_on_face");
        const bar = findChild(window, "textBar");
        verify(tool.isActive && bar.visible);
        waitForItemPolished(bar);
        mouseClick(findChild(bar, "textCut"));
        verify(tool.cuts);
        mouseClick(view, view.width / 2, view.height / 2);
        tryVerify(() => !tool.isActive && panel.visible);
        compare(model.objectCount, 1);
        verify(model.hasHoles);
        tryVerify(() => field.activeFocus);
        keyClick(Qt.Key_Escape);
        view.trigger("insert.text_on_face");
        keyClick(Qt.Key_Escape);
        verify(!tool.isActive);
    }

    function test_checks_stay_while_objects_are_moved() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const fit = findChild(window, "fitTool");
        const balance = findChild(window, "balanceTool");
        const fitBar = findChild(window, "fitBar");
        const balanceBar = findChild(window, "balanceBar");
        const fitItem = findChild(window, "checkFitItem");
        verify(!fitItem.enabled);
        view.trigger("insert.box");
        view.trigger("insert.box");
        model.moveSelectionTo(0, model.selectionPosition[0]);
        view.trigger("view.section");
        view.trigger("view.check_fit");
        view.trigger("view.balance");
        verify(fit.isActive && balance.isActive && fitItem.checked);
        verify(findChild(window, "transformBar").visible);
        const section = findChild(window, "sectionBar");
        waitForItemPolished(balanceBar);
        verify(fitBar.y >= section.y + section.height && balanceBar.y >= fitBar.y + fitBar.height);
        tryVerify(() => !fit.isWorking && !balance.isWorking);
        compare(balance.lines.length, 2);
        view.trigger("view.check_fit");
        view.trigger("view.balance");
        verify(!fitBar.visible && !balanceBar.visible);

        view.trigger("view.overhangs");
        const overhangBar = findChild(window, "overhangBar");
        verify(overhangBar.visible && findChild(window, "overhangItem").checked);
        const angle = findChild(overhangBar, "overhangAngle");
        waitForItemPolished(overhangBar);
        window.requestActivate();
        tryCompare(window, "active", true);
        mouseClick(angle);
        verify(overhangBar.hasKeyboard);

        // Thin walls have the same color, so only one of both is shown.
        view.trigger("view.thin_walls");
        const wallBar = findChild(window, "thinWallBar");
        verify(!overhangBar.visible && wallBar.visible);
        verify(findChild(window, "thinWallItem").checked && !findChild(window, "overhangItem").checked);
        waitForItemPolished(wallBar);
        const limit = findChild(wallBar, "thinWallLimit");
        mouseClick(limit);
        verify(wallBar.hasKeyboard);
        limit.selectAll();
        keyClick(Qt.Key_2);
        keyClick(Qt.Key_Return);
        compare(UserSettings.thinWall, 2);
        UserSettings.thinWall = 0.8;
        view.trigger("view.overhangs");
        verify(overhangBar.visible && !wallBar.visible);
        view.trigger("view.overhangs");
        verify(!overhangBar.visible);
    }

    function test_bars_for_the_section_and_measuring_fit_beside_the_objects() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const measureBar = findChild(window, "measureBar");
        const sectionBar = findChild(window, "sectionBar");
        const tool = findChild(window, "measureTool");
        view.document.addBox();
        view.zoomToFit();
        verify(findChild(window, "transformBar").visible);
        view.trigger("view.section");
        view.trigger("view.measure");
        verify(sectionBar.visible && measureBar.visible);
        verify(!findChild(window, "transformBar").visible);
        verify(tool.selectionText !== "");
        view.trigger("view.section");
        // Two sides of it give the most numbers.
        for (const side of ["left", "right"]) {
            view.trigger("view." + side);
            waitForItemPolished(view);
            mouseClick(view, view.width / 2, view.height / 2);
        }
        tryVerify(() => tool.names.length === 6);
        waitForItemPolished(measureBar);
        verify(measureBar.width <= view.width, `${measureBar.width} is wider than ${view.width}`);
        mouseClick(findChild(measureBar, "measureKeepButton"));
        compare(view.document.undoName, "Keep Dimension");
        waitForPolish(window);
        mouseClick(findChild(view, "dimensionRemove0"));
        compare(view.document.undoName, "Remove Dimension");
        compare(findChild(view, "dimensionLabel0"), null);
        mouseClick(findChild(measureBar, "measureCloseButton"));
        verify(!measureBar.visible);
    }

    function test_switches_between_print_preview_and_design() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const zeroLabel = findChild(findChild(window, "transformBar"), "zeroLabel");
        const design = findChild(window, "designButton");
        const preview = findChild(window, "previewButton");
        model.addBox();
        model.moveSelectionTo(0, 60);
        model.moveSelectionTo(1, 70);
        window.requestActivate();
        tryCompare(window, "active", true);
        verify(waitForPolish(window));
        const steps = model.undoText;
        verify(preview.checked && !design.checked);
        verify(findChild(view, "plateLabel0").visible);
        compare(zeroLabel.text, "from the plate's corner");

        mouseClick(design);
        verify(UserSettings.designMode && design.checked && !preview.checked);
        compare(view.plateLabels.length, 0);
        verify(view.axisLabels.rowCount() > 0);
        compare(zeroLabel.text, "from the origin");
        compare(findChild(findChild(window, "transformBar"), "numberX").text, "60.00");
        verify(!findChild(window, "plateMenu").enabled);

        // The document is the same.
        compare(model.undoText, steps);

        // Its key, and what shows the mode follows.
        view.forceActiveFocus();
        keyClick("G");
        verify(!UserSettings.designMode && preview.checked && !design.checked);
        compare(view.axisLabels.rowCount(), 0);
        keyClick("G");
        verify(UserSettings.designMode && design.checked);
        UserSettings.designMode = false;
    }

    function test_ground_settings_choose_the_origin_and_the_step() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const dialog = findChild(window, "groundDialog");
        const inside = name => findChild(dialog.contentItem, name);
        UserSettings.designMode = true;
        model.addBox();
        model.moveSelectionTo(0, 60);
        window.requestActivate();
        tryCompare(window, "active", true);
        dialog.open();
        tryVerify(() => dialog.opened);

        mouseClick(inside("middleButton"));
        verify(UserSettings.originInMiddle);
        compare(model.selectionPosition[0], 60 - model.plateSize.width / 2);

        mouseClick(inside("fixedStepBox"));
        compare(UserSettings.groundStep, 10);
        const field = inside("groundStepField");
        mouseClick(field);
        keyClick("A", Qt.ControlModifier);
        for (const key of ["2", ".", "5"])
            keyClick(key);
        keyClick(Qt.Key_Return);
        compare(UserSettings.groundStep, 2.5);
        mouseClick(inside("fixedStepBox"));
        compare(UserSettings.groundStep, 0);

        // Above the box, the point is on the box.
        mouseClick(inside("placeButton"));
        tryVerify(() => !dialog.visible);
        compare(view.picking, 3);
        view.trigger("view.top");
        view.trigger("view.zoom_to_selection");
        mouseClick(view, view.width / 2, view.height / 2);
        compare(view.picking, 0);
        verify(model.hasPlacedOrigin);
        fuzzyCompare(model.selectionPosition[0], 0, 0.5);
        fuzzyCompare(model.selectionPosition[2], -model.selectionSize[2], 1e-6);
        // Plates don't care.
        UserSettings.designMode = false;
        compare(model.selectionPosition[0], 60);
        compare(model.selectionPosition[2], 0);
        UserSettings.designMode = true;
        dialog.open();
        tryVerify(() => dialog.opened);
        verify(inside("placedButton").checked);
        mouseClick(inside("cornerButton"));
        verify(!model.hasPlacedOrigin && inside("cornerButton").checked && !inside("middleButton").checked);
        compare(model.selectionPosition[0], 60);
        dialog.close();
        UserSettings.designMode = false;
    }

    function test_the_list_says_what_is_below_the_plate_only_in_print_preview() {
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const model = view.document;
        const list = findChild(window, "objectList");
        model.addBox();
        model.moveSelectionTo(2, -100);
        tryVerify(() => list.itemAtIndex(0)?.Accessible.name.includes("Below the plate"));
        UserSettings.designMode = true;
        tryVerify(() => list.itemAtIndex(0) && !list.itemAtIndex(0).Accessible.name.includes("Below the plate"));
        UserSettings.designMode = false;
    }
}
