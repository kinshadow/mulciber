import QtQuick
import QtQuick.Controls
import QtTest
import App

TestCase {
    id: testCase

    name: "Controls"
    width: 400
    height: 300
    visible: true
    when: windowShown

    property var window
    property var catcher

    Component {
        id: mainComponent

        Main {}
    }

    Component {
        id: modelComponent

        ControlsModel {}
    }

    Component {
        id: catcherComponent

        InputCatcher {
            width: 200
            height: 200
        }
    }

    SignalSpy {
        id: spy
    }

    function init() {
        testFiles.openProfile(testFiles.url("missing/profile.xml"));
        UserSettings.useDefaults();
        window = createTemporaryObject(mainComponent, testCase);
        window.requestActivate();
        tryCompare(window, "active", true);
    }

    function cleanup() {
        const model = createTemporaryObject(modelComponent, testCase);
        model.resetAll();
    }

    function openControls() {
        const dialog = findChild(window, "settingsDialog");
        dialog.openControls();
        tryCompare(dialog, "opened", true);
        return findChild(window, "controlsList");
    }

    // The row of an action, after searching for it.
    function rowOf(list, words, action) {
        const search = findChild(window, "controlsSearch");
        search.clear();
        search.text = words;
        search.textEdited();
        list.forceLayout();
        const row = findChild(list, "controls " + action);
        verify(row);
        return row;
    }

    function startAdding(row) {
        mouseClick(findChild(row, "add " + row.action));
        const dialog = findChild(window, "inputDialog");
        tryCompare(dialog, "opened", true);
        catcher = findChild(window, "inputCatcher");
        tryCompare(catcher, "activeFocus", true);
        return dialog;
    }

    function test_every_action_has_a_name() {
        const model = createTemporaryObject(modelComponent, testCase);
        const all = Object.keys(Controls.inputTexts);
        verify(all.length > 90);
        compare(model.count, all.length);
        for (const action of all)
            verify(model.nameOf(action) !== action, action);
    }

    function test_an_input_is_added_by_pressing_it_and_works_at_once() {
        const view = findChild(window, "viewport") as Viewport;
        const list = openControls();
        const dialog = startAdding(rowOf(list, "isometric", "view.isometric"));
        const button = findChild(window, "useInputButton");
        verify(!button.enabled);
        keyClick(Qt.Key_J, Qt.ControlModifier);
        compare(dialog.input, "Ctrl+J");
        compare(findChild(window, "inputMessage").text, "");
        mouseClick(button);
        tryCompare(dialog, "visible", false);
        compare(Controls.shortcuts["view.isometric"], ["4", "Ctrl+J"]);
        findChild(window, "settingsDialog").close();
        tryCompare(window, "hasOpenDialog", false);
        view.trigger("view.front");
        const front = view.azimuth;
        keyClick(Qt.Key_J, Qt.ControlModifier);
        verify(view.azimuth !== front);
    }

    function test_a_conflict_names_the_other_action_and_can_be_canceled() {
        const list = openControls();
        const row = rowOf(list, "wireframe", "view.wireframe");
        const dialog = startAdding(row);
        keyClick(Qt.Key_W);
        const message = findChild(window, "inputMessage");
        verify(message.text.includes("“Move”"), message.text);
        const button = findChild(window, "useInputButton");
        compare(button.text, "Replace");
        keyClick(Qt.Key_Escape);
        tryCompare(dialog, "visible", false);
        compare(Controls.shortcuts["arrange.move"], ["W"]);

        startAdding(row);
        keyClick(Qt.Key_W);
        mouseClick(button);
        tryCompare(dialog, "visible", false);
        compare(Controls.shortcuts["arrange.move"], []);
        compare(Controls.shortcuts["view.wireframe"], ["W"]);

        // The tool gets its key back when the other action gives it up.
        mouseClick(findChild(row, "reset view.wireframe"));
        compare(Controls.shortcuts["arrange.move"], ["W"]);
    }

    function test_inputs_that_cannot_work_are_refused() {
        const list = openControls();
        const dialog = startAdding(rowOf(list, "pan", "camera.pan"));
        const button = findChild(window, "useInputButton");
        const message = findChild(window, "inputMessage");
        keyClick(Qt.Key_J);
        compare(dialog.input, "J");
        verify(!button.enabled);
        verify(message.text !== "");
        mouseDrag(catcher, 20, 20, 60, 0, Qt.RightButton, Qt.ControlModifier);
        compare(dialog.input, "Ctrl+Right+Drag");
        verify(button.enabled);
        mouseWheel(catcher, 20, 20, 0, 120, Qt.NoButton, Qt.MetaModifier);
        verify(!button.enabled);
        verify(message.text !== "");
        dialog.close();
        const model = createTemporaryObject(modelComponent, testCase);
        verify(model.problemWith("view.front", "Tab") !== "");
        model.add("view.front", "Tab");
        compare(Controls.shortcuts["view.front"], ["1"]);
    }

    function test_an_input_can_be_chosen_from_lists() {
        const list = openControls();
        const dialog = startAdding(rowOf(list, "pan", "camera.pan"));
        const box = findChild(window, "choiceBox");
        const names = box.model.map(choice => choice.input);
        verify(names.includes("Back+Drag"));
        verify(!names.includes("A"));
        box.currentIndex = names.indexOf("Back+Drag");
        box.activated(box.currentIndex);
        compare(dialog.input, "Back+Drag");
        dialog.close();
    }

    function test_removing_and_resetting() {
        const list = openControls();
        const row = rowOf(list, "pan", "camera.pan");
        mouseClick(findChild(row, "input camera.pan Middle+Drag"));
        verify(row.isChanged);
        compare(row.inputs.length, 2);
        const model = createTemporaryObject(modelComponent, testCase);
        model.add("camera.orbit", "Middle+Drag");
        // The user gave it to orbiting, so it stays there.
        mouseClick(findChild(row, "reset camera.pan"));
        const message = findChild(window, "controlsMessage");
        verify(message.text.includes("“Orbit”"), message.text);
        compare(model.ownerOf("Middle+Drag"), "camera.orbit");

        mouseClick(findChild(window, "resetAllButton"));
        const dialog = findChild(window, "resetControlsDialog");
        tryCompare(dialog, "opened", true);
        dialog.reset();
        compare(model.ownerOf("Middle+Drag"), "camera.pan");
        verify(!model.hasChanges);
    }

    function test_finding_an_action_by_its_input() {
        const list = openControls();
        mouseClick(findChild(window, "findInputButton"));
        const dialog = findChild(window, "inputDialog");
        tryCompare(dialog, "opened", true);
        catcher = findChild(window, "inputCatcher");
        tryCompare(catcher, "activeFocus", true);
        // Known as soon as it is a drag.
        mousePress(catcher, 20, 20, Qt.MiddleButton);
        mouseMove(catcher, 60, 20, -1, Qt.MiddleButton);
        tryCompare(dialog, "visible", false);
        compare(list.count, 1);
        list.forceLayout();
        verify(findChild(list, "controls camera.pan"));
        // Words are also looked for in the inputs.
        rowOf(list, "middle drag", "camera.pan");
        compare(list.count, 1);
    }

    function test_the_area_tells_what_was_done() {
        const area = createTemporaryObject(catcherComponent, testCase);
        window.close();
        area.Window.window.requestActivate();
        tryCompare(area.Window, "active", true);
        area.forceActiveFocus();
        spy.target = area;
        spy.signalName = "caught";
        verify(waitForRendering(area));
        mouseClick(area, 50, 50);
        compare(spy.count, 1);
        const last = () => spy.signalArguments[spy.count - 1][0];
        mouseClick(area, 50, 50, Qt.BackButton, Qt.ShiftModifier);
        compare(last(), "Shift+Back+Click");
        mouseDoubleClickSequence(area, 50, 50);
        compare(last(), "Left+DoubleClick");
        mouseDrag(area, 50, 50, 50, 0, Qt.LeftButton, Qt.AltModifier);
        compare(last(), "Alt+Left+Drag");
        mouseWheel(area, 50, 50, 0, 120);
        compare(last(), "Wheel");
        keyClick(Qt.Key_PageUp, Qt.ShiftModifier);
        compare(last(), "Shift+PgUp");
        keyClick(Qt.Key_Delete);
        compare(last(), "Delete");
        // How American keyboards make a plus.
        keyClick(Qt.Key_Plus, Qt.ShiftModifier);
        compare(last(), "+");
        keyClick(Qt.Key_Plus, Qt.ControlModifier);
        compare(last(), "Ctrl++");
        const count = spy.count;
        keyClick(Qt.Key_Control);
        compare(spy.count, count);
        area.catchesHeldKeys = true;
        keyClick(Qt.Key_Control);
        compare(last(), "Ctrl");
        spy.target = null;
    }

    function test_clicks_can_start_actions() {
        const model = createTemporaryObject(modelComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        view.document.addBox();
        verify(waitForRendering(view));
        model.add("edit.undo", "Back+Click");
        model.add("select.all", "Left+DoubleClick");
        view.document.clearSelection();
        mouseDoubleClickSequence(view, 5, 5);
        compare(view.document.selectedCount, 1);
        mouseClick(view, 5, 5, Qt.BackButton);
        compare(view.document.objectCount, 0);
    }

    // The IDs of all actions in the menus.
    function menuActions() {
        const result = new Set();
        const visit = menu => {
            for (let i = 0; i < menu.count; ++i) {
                const item = menu.itemAt(i);
                if (item.subMenu)
                    visit(item.subMenu);
                else if (item.actionId)
                    result.add(item.actionId);
            }
        };
        window.menuBar.menus.forEach(visit);
        return result;
    }

    function test_nothing_is_out_of_reach_without_any_input() {
        const model = createTemporaryObject(modelComponent, testCase);
        const inMenus = menuActions();
        for (const action of [...Controls.viewActions, ...Controls.windowActions])
            verify(inMenus.has(action), action);

        for (const action of Object.keys(Controls.inputTexts)) {
            while (Controls.inputTexts[action] !== "") {
                const input = model.ownerOf("Left+Click") === action ? "Left+Click" : inputOf(model, action);
                model.remove(action, input);
            }
        }
        const view = findChild(window, "viewport") as Viewport;
        view.document.addBox();
        view.document.clearSelection();
        // The list still selects.
        const objects = findChild(window, "objectList");
        tryVerify(() => objects.count > 0 && objects.itemAtIndex(objects.count - 1));
        verify(waitForRendering(objects));
        mouseClick(objects.itemAtIndex(objects.count - 1));
        compare(view.document.selectedCount, 1);
        // The page can still be used.
        const list = openControls();
        const dialog = startAdding(rowOf(list, "zoom to fit", "view.zoom_to_fit"));
        keyClick(Qt.Key_Z);
        mouseClick(findChild(window, "useInputButton"));
        tryCompare(dialog, "visible", false);
        compare(Controls.shortcuts["view.zoom_to_fit"], ["Z"]);
    }

    function inputOf(model, action) {
        const role = Qt.UserRole + 3;
        for (let i = 0; i < model.count; ++i) {
            const index = model.index(i, 0);
            if (model.data(index, Qt.UserRole) === action)
                return model.data(index, role)[0].input;
        }
        return "";
    }

    function test_menus_show_the_inputs() {
        const model = createTemporaryObject(modelComponent, testCase);
        model.add("view.xray", "Ctrl+J");
        const text = Controls.inputTexts["view.xray"];
        verify(text !== "");
        const menu = findChild(window, "viewMenu");
        let shown = "";
        for (let i = 0; i < menu.count; ++i)
            if (menu.itemAt(i)?.actionId === "view.xray")
                shown = menu.itemAt(i).inputText;
        compare(shown, text);
        compare(Controls.withInput("X", text), `X (${text})`);
    }

    function test_changes_are_saved_and_read_again() {
        const file = testFiles.url("inputs.xml");
        testFiles.openProfile(file);
        const model = createTemporaryObject(modelComponent, testCase);
        model.add("view.front", "Ctrl+Shift+Right+Click");
        tryVerify(() => String(testFiles.read(file)).includes("<input>Ctrl+Shift+Right+Click</input>"));
        model.resetAll();
        tryVerify(() => !String(testFiles.read(file)).includes("<input>"));
        model.add("view.front", "F9");
        tryVerify(() => String(testFiles.read(file)).includes("F9"));
        testFiles.openProfile(file);
        compare(Controls.shortcuts["view.front"], ["1", "F9"]);
    }

    function test_starting_from_a_preset() {
        openControls();
        const label = findChild(window, "presetLabel");
        const names = ["Mulciber", "Like 3D Builder", "Like Bambu Studio", "Like Blender"];
        compare(label.text, "Preset: Mulciber");
        const dialog = findChild(window, "presetDialog");
        const expected = [["view.front", "1"], ["camera.pan", "Right+Drag"], ["view.top", "Ctrl+1"], ["view.top", "7"]];
        const model = createTemporaryObject(modelComponent, testCase);
        for (const number of [1, 2, 3, 0]) {
            mouseClick(findChild(window, "presetButton"));
            tryCompare(dialog, "opened", true);
            const choice = findChild(dialog.contentItem, "preset" + number);
            verify(!findChild(dialog.footer, "usePresetButton").enabled);
            waitForItemPolished(choice);
            mouseClick(choice);
            mouseClick(findChild(dialog.footer, "usePresetButton"));
            tryCompare(dialog, "visible", false);
            compare(label.text, "Preset: " + names[number]);
            compare(model.ownerOf(expected[number][1]), expected[number][0]);
        }
        verify(!model.hasChanges);
        model.add("view.front", "F9");
        compare(label.text, "Your own controls");
        mouseClick(findChild(window, "presetButton"));
        tryCompare(dialog, "opened", true);
        verify(findChild(dialog.contentItem, "ownControlsWarning").visible);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(model.ownerOf("F9"), "view.front");
    }

    function test_the_number_pad_works_as_in_blender() {
        const model = createTemporaryObject(modelComponent, testCase);
        model.usePreset(3);
        const before = UserSettings.orthographic;
        findChild(window, "viewport").forceActiveFocus();
        keyClick(Qt.Key_5, Qt.KeypadModifier);
        tryVerify(() => UserSettings.orthographic !== before);
        keyClick(Qt.Key_5);
        tryCompare(UserSettings, "orthographic", before);
    }

    function test_a_set_of_controls_is_saved_and_loaded() {
        const model = createTemporaryObject(modelComponent, testCase);
        const profile = findChild(window, "profileDialog") as ProfileDialog;
        const transfer = findChild(window, "profileTransfer") as ProfileTransfer;
        const file = testFiles.url("my controls.xml");
        model.usePreset(3);
        model.add("view.xray", "F9");
        model.remove("camera.pan", "Shift+Right+Drag");
        UserSettings.panSpeed = 2;
        const wanted = JSON.stringify(Controls.shortcuts);
        transfer.startControlsExport();
        transfer.exportTo(file);
        verify(!String(testFiles.read(file)).includes("panSpeed"));

        model.resetAll();
        model.add("view.front", "F9");
        profile.importControlsFrom(file);
        tryCompare(profile, "opened", true);
        compare(transfer.sections.length, 1);
        verify(transfer.sections[0].changes.length > 10);
        mouseClick(findChild(profile.footer, "finishButton"));
        tryCompare(profile, "visible", false);
        compare(JSON.stringify(Controls.shortcuts), wanted);
        compare(model.ownerOf("F9"), "view.xray");
        compare(model.ownerOf("Shift+Right+Drag"), "");
        compare(UserSettings.panSpeed, 2);
        UserSettings.panSpeed = 1;

        // The defaults are a set too.
        model.resetAll();
        transfer.startControlsExport();
        transfer.exportTo(file);
        model.usePreset(1);
        verify(transfer.startControlsImport(file));
        transfer.finish();
        verify(!model.hasChanges);
    }

    function test_trying_out_controls_on_a_sample() {
        openControls();
        mouseClick(findChild(window, "tryOutButton"));
        const view = findChild(window, "sampleView") as Viewport;
        const says = findChild(window, "sampleSays");
        const model = createTemporaryObject(modelComponent, testCase);
        // The dialog gets wider first.
        tryVerify(() => view.width > 300 && view.height > 300);
        waitForItemPolished(view);
        compare(view.document.objectCount, 3);
        tryCompare(view, "activeFocus", true);

        const azimuth = view.azimuth;
        mouseDrag(view, 20, 20, 60, 0, Qt.RightButton);
        verify(view.azimuth !== azimuth);
        compare(says.text, model.textOf("Right+Drag") + ": Orbit");
        mouseWheel(view, 50, 50, 0, 120);
        compare(says.text, model.textOf("Wheel") + ": Zoom");
        keyClick(Qt.Key_A, Qt.ControlModifier);
        compare(view.document.selectedCount, 3);
        compare(findChild(window, "viewport").document.selectedCount, 0);

        // Settings are for the whole app, so they stay.
        const orthographic = UserSettings.orthographic;
        keyClick(Qt.Key_5);
        verify(says.text.includes("isn't done here"), says.text);
        compare(UserSettings.orthographic, orthographic);
        keyClick(Qt.Key_F9);
        compare(says.text, "F9 does nothing.");

        // Changes work at once.
        model.add("select.clear", "F9");
        keyClick(Qt.Key_F9);
        compare(view.document.selectedCount, 0);
        mouseDrag(view, 20, 20, 60, 0, Qt.RightButton);
        model.usePreset(1);
        mouseDrag(view, 20, 20, 60, 0, Qt.RightButton);
        compare(says.text, model.textOf("Right+Drag") + ": Pan");

        // The window's own document was left alone.
        compare(findChild(window, "viewport").document.objectCount, 0);
        const dialog = findChild(window, "settingsDialog");
        keyClick(Qt.Key_Escape);
        tryCompare(dialog, "visible", false);
        tryVerify(() => findChild(window, "sampleView") === null);
    }
}
