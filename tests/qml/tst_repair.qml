import QtQuick
import QtTest
import App

// Repairing objects in the main window.
TestCase {
    id: testCase

    name: "Repair"
    when: windowShown

    // From RepairTool::State.
    readonly property int idle: 0
    readonly property int asking: 1
    readonly property int working: 2
    readonly property int done: 3
    readonly property int failed: 4

    Component {
        id: mainComponent

        Main {}
    }

    function cleanup() {
        UserSettings.repairMemoryMib = 0;
        UserSettings.warnAboutRepairMemory = true;
    }

    // An object with a hole, and another one without faults.
    function open(): var {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const view = findChild(window, "viewport") as Viewport;
        const list = findChild(window, "objectList");
        view.document.open(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        tryCompare(list, "count", 2);
        tryVerify(() => list.itemAtIndex(0)?.isFaulty ?? false);
        window.requestActivate();
        tryCompare(window, "active", true);
        return [window, view, findChild(window, "repairTool") as RepairTool, list];
    }

    function test_the_button_repairs_what_is_selected() {
        const [window, view, tool, list] = open();
        const bar = findChild(window, "repairBar");
        mouseClick(list.itemAtIndex(0), 20, 10);
        const button = findChild(window, "repairButton");
        tryCompare(button, "visible", true);
        verify(waitForPolish(window));
        mouseClick(button);
        tryCompare(tool, "state", done);
        verify(bar.visible);
        verify(!findChild(window, "transformBar").visible);
        compare(tool.report[0], "Repaired.");
        verify(tool.report.includes("Fill holes: 1"), tool.report.join("; "));
        compare(view.document.undoName, "Repair");
        compare(view.document.selectedCount, 1);
        tryVerify(() => list.itemAtIndex(0) !== null && !list.itemAtIndex(0).isFaulty);
        // Checking the new mesh must not close it.
        compare(tool.state, done);

        verify(waitForPolish(window));
        mouseClick(findChild(window, "repairUndo"));
        compare(tool.state, idle);
        verify(!bar.visible);
        compare(view.document.undoName, "");
        tryVerify(() => list.itemAtIndex(0)?.isFaulty ?? false);
    }

    function test_without_a_selection_everything_faulty_is_repaired() {
        const [, view, tool, list] = open();
        compare(view.document.selectedCount, 0);
        view.trigger("edit.repair");
        tryCompare(tool, "state", done);
        compare(tool.subject, `“${list.itemAtIndex(0).ownName}”`);
        verify(tool.canUndo);
        // Escape closes the report, and leaves the repair.
        view.trigger("select.clear");
        compare(tool.state, idle);
        compare(view.document.undoName, "Repair");

        view.trigger("select.all");
        view.trigger("edit.repair");
        tryCompare(tool, "state", done);
        compare(tool.report, ["There was nothing to repair."]);
        verify(!tool.canUndo);
        view.document.addBox();
        compare(tool.state, idle);
    }

    function test_one_hole_can_be_filled() {
        const [window, view, tool, list] = open();
        mouseClick(list.itemAtIndex(0), 20, 10);
        const faults = findChild(window, "faultList");
        tryCompare(faults, "count", 1);
        tryVerify(() => faults.itemAtIndex(0) !== null);
        verify(waitForPolish(window));
        mouseClick(findChild(faults.itemAtIndex(0), "fillButton"));
        tryCompare(tool, "state", done);
        compare(view.document.undoName, "Fill Hole");
        tryCompare(faults, "count", 0);
    }

    function test_canceling_and_editing_stop_a_repair() {
        const [, view, tool, list] = open();
        view.trigger("edit.repair");
        compare(tool.state, working);
        verify(!tool.isShown);
        // Doesn't start a second one, or something else.
        view.trigger("edit.repair");
        view.trigger("view.measure");
        compare(tool.state, working);
        view.trigger("select.clear");
        compare(tool.state, idle);
        wait(100);
        compare(tool.state, idle);
        compare(view.document.undoName, "");
        verify(list.itemAtIndex(0).isFaulty);

        view.trigger("edit.repair");
        view.document.addBox();
        compare(tool.state, failed);
        verify(tool.isShown);
        verify(tool.report[0].includes("changed meanwhile"));
        wait(100);
        compare(view.document.undoName, "Add Box");
    }

    function test_combining_offers_to_repair() {
        const [window, view, tool] = open();
        view.document.selectAll();
        view.trigger("edit.merge");
        const button = findChild(window, "solidToolRepair");
        tryCompare(button, "visible", true);
        verify(waitForPolish(window));
        mouseClick(button);
        tryCompare(tool, "state", done);
        verify(!findChild(window, "solidToolBar").visible);
        compare(view.document.undoName, "Repair");
        compare(view.document.selectedCount, 2);
        view.trigger("edit.merge");
        compare(tool.state, idle);
        verify(findChild(window, "solidToolBar").visible);
        const solid = findChild(window, "solidTool") as SolidTool;
        tryCompare(solid, "isWorking", false);
        verify(!solid.needsRepair);
    }

    function test_it_asks_before_a_repair_that_may_need_too_much() {
        const [window, view, tool] = open();
        UserSettings.repairMemoryMib = 256;
        view.document.addTestSphere(500000);
        view.trigger("edit.repair");
        compare(tool.state, asking);
        verify(tool.report[0].includes("256.0 MB"), tool.report[0]);
        verify(findChild(window, "repairGoOn").visible);
        tool.cancel();
        compare(tool.state, idle);
        view.trigger("edit.repair");
        tool.goOn();
        compare(tool.state, working);
        // Takes over 30 s with the address sanitizer.
        tryVerify(() => tool.state !== working, 90000);
        verify(tool.state === done || tool.report[0].includes("256.0 MB"));
    }

    function openScripts(window: var): var {
        const dialog = findChild(window, "repairScriptsDialog");
        window.windowActions["edit.repair_scripts"].trigger();
        tryCompare(dialog, "opened", true);
        verify(waitForPolish(window));
        return [dialog, findChild(dialog, "repairScripts") as RepairScripts];
    }

    function removeOwnScripts(scripts: RepairScripts) {
        while (scripts.names.length > 3) {
            scripts.current = 3;
            scripts.remove();
        }
    }

    function test_scripts_can_be_copied_changed_and_run() {
        const [window, view, tool, list] = open();
        const [dialog, scripts] = openScripts(window);
        compare(scripts.names, ["Simple", "Standard", "Rebuild"]);
        compare(scripts.current, 1);
        verify(!scripts.isOwn);
        verify(!findChild(dialog, "removeScriptButton").enabled);
        scripts.current = 0;
        compare(scripts.steps.length, 6);
        mouseClick(findChild(dialog, "copyScriptButton"));
        compare(scripts.name, "My Simple");
        verify(scripts.isOwn);
        const field = findChild(dialog, "scriptNameField");
        tryCompare(field, "activeFocus", true);
        field.text = "standard";
        field.editingFinished();
        verify(findChild(dialog, "scriptNameError").visible);
        compare(field.text, "My Simple");
        field.text = " Größe <b> ";
        field.editingFinished();
        verify(!findChild(dialog, "scriptNameError").visible);
        compare(scripts.name, "Größe <b>");

        // Only filling and then removing what is faulty are left.
        for (let i = 0; i < 3; ++i)
            scripts.removeStep(0);
        scripts.removeStep(2);
        compare(scripts.steps.map(step => step.name), ["Fill holes", "Remove faulty triangles"]);
        verify(waitForPolish(window));
        scripts.moveStep(1, 0);
        compare(scripts.steps[1].name, "Fill holes");
        scripts.set(1, "largest", 1);
        scripts.set(1, "is_curved", 5);
        compare(scripts.steps[1].settings.map(setting => setting.value), [1, 0, 1]);
        compare(scripts.steps[1].note, "");
        verify(scripts.canRun);

        // The hole is larger than that.
        verify(waitForPolish(window));
        mouseClick(findChild(dialog, "runScriptButton"));
        verify(!dialog.visible);
        tryCompare(tool, "state", done);
        compare(tool.title, "Größe <b>");
        compare(tool.report[0], "Nothing could be repaired. Faults that are left: 1");
        verify(!tool.canUndo);
        verify(list.itemAtIndex(0).isFaulty);
        scripts.set(1, "largest", 0);
        view.repairWith(scripts, 0);
        tryVerify(() => tool.state === done && tool.canUndo);
        compare(view.document.undoName, "Größe <b>");
        removeOwnScripts(scripts);
        compare(scripts.current, 0);
    }

    function test_scripts_can_be_shared() {
        const window = createTemporaryObject(mainComponent, testCase);
        if (!window.viewportAvailable)
            skip("no graphics driver");
        const [, scripts] = openScripts(window);
        scripts.copy();
        scripts.rename("Mine");
        const file = testFiles.url("script.xml");
        verify(scripts.exportTo(file));
        const text = String(testFiles.read(file));
        verify(text.includes('<script name="Mine">'), text);
        verify(!text.includes("memoryLimitMiB"), text);
        compare(scripts.importFrom(file), "You have this script already.");
        scripts.removeStep(0);
        compare(scripts.importFrom(file), "Added: Mine 2");
        compare(scripts.names.slice(3), ["Mine", "Mine 2"]);
        compare(scripts.name, "Mine 2");
        compare(scripts.steps.length, 10);

        testFiles.write(file, '<mulciberProfile version="1"><repair><script name="New"><step operation="stitch" version="77"/><step operation="from_the_future"/></script></repair></mulciberProfile>');
        compare(scripts.importFrom(file), "Added: New");
        verify(scripts.steps[0].note.includes("another version"), scripts.steps[0].note);
        verify(scripts.steps[1].note.includes("doesn't have"), scripts.steps[1].note);
        verify(!scripts.canRun);
        testFiles.write(file, '<mulciberProfile version="1"/>');
        verify(scripts.importFrom(file).includes("no repair script"));
        testFiles.write(file, "hello");
        verify(scripts.importFrom(file).includes("can't be read"));
        removeOwnScripts(scripts);
    }

    function test_stopping_keeps_what_is_finished() {
        const [window, view, tool, list] = open();
        const [dialog, scripts] = openScripts(window);
        const file = testFiles.url("slow.xml");
        // Wrapping this finely takes far longer than the test in any build, and stops at once.
        testFiles.write(file, '<mulciberProfile version="1"><repair><script name="Slow"><step operation="fill_holes" version="1"/><step operation="wrap" version="1" precision="0.15"/></script></repair></mulciberProfile>');
        compare(scripts.importFrom(file), "Added: Slow");
        dialog.close();
        tryCompare(window, "hasOpenDialog", false);
        // A computer with little free memory would ask first.
        const warned = UserSettings.warnAboutRepairMemory;
        UserSettings.warnAboutRepairMemory = false;
        view.repairWith(scripts, 0);
        UserSettings.warnAboutRepairMemory = warned;
        compare(tool.state, working);
        const button = findChild(window, "repairStopHere");
        tryCompare(button, "visible", true);
        tryCompare(button, "enabled", true, 20000);
        verify(waitForPolish(window));
        mouseClick(button);
        verify(!button.enabled);
        tryCompare(tool, "state", done, 20000);
        compare(tool.report[0], "Stopped. What was finished until then is kept.");
        compare(view.document.undoName, "Slow");
        verify(tool.canUndo);
        tryVerify(() => !(list.itemAtIndex(0)?.isFaulty ?? true));
        tool.undo();
        verify(view.document.undoName !== "Slow");
        tryVerify(() => list.itemAtIndex(0)?.isFaulty ?? false);
        removeOwnScripts(scripts);
    }

    function test_the_result_can_be_compared() {
        const [window, view, tool] = open();
        const box = findChild(window, "repairShownBox");
        view.trigger("edit.repair");
        tryCompare(tool, "state", done);
        verify(box.visible);
        compare(tool.change, "");
        verify(!findChild(window, "repairChangePlace").visible);
        tool.shown = RepairTool.Both;
        tryVerify(() => tool.change.includes("The surface is at most"), 5000, tool.change);
        verify(findChild(window, "repairLegend").visible);
        const button = findChild(window, "repairChangePlace");
        verify(waitForPolish(window));
        verify(button.visible);
        mouseClick(button);
        tool.shown = RepairTool.Original;
        compare(box.currentIndex, 2);
        verify(!findChild(window, "repairLegend").visible);
        // Only the picture was another.
        compare(view.document.undoName, "Repair");
        tool.cancel();
        compare(tool.shown, RepairTool.Result);
        compare(tool.change, "");
    }

    function test_rebuilding_is_offered_if_faults_are_left() {
        const [window, view, tool] = open();
        view.document.open(Qt.resolvedUrl("../data/crossing_boxes.stl"));
        tryCompare(view.document, "objectCount", 1);
        const [dialog, scripts] = openScripts(window);
        scripts.current = 0;
        dialog.close();
        tryCompare(window, "hasOpenDialog", false);
        view.repairWith(scripts, 0);
        tryCompare(tool, "state", done);
        const button = findChild(window, "repairRebuild");
        // The crossings are found a little later.
        tryCompare(button, "visible", true);
        // Two closed boxes that overlap don't need it.
        verify(tool.report.some(line => line.startsWith("It is closed, so")), tool.report);
        verify(waitForPolish(window));
        mouseClick(button);
        compare(tool.state, working);
        compare(tool.title, "Rebuild");
        verify(!tool.hasSteps);
        tool.cancel();
        compare(tool.state, idle);
    }

    function test_rebuilding_can_be_tried_with_other_values() {
        const [window, view, tool] = open();
        view.document.open(Qt.resolvedUrl("../data/crossing_boxes.stl"));
        tryCompare(view.document, "objectCount", 1);
        const [dialog, scripts] = openScripts(window);
        scripts.current = 0;
        dialog.close();
        tryCompare(window, "hasOpenDialog", false);
        view.repairWith(scripts, 0);
        tryCompare(tool, "canRebuild", true);
        const undo = view.document.undoName;
        const field = findChild(window, "rebuildPrecision");
        const usual = tool.rebuildPrecision;
        verify(usual > 0);
        verify(waitForPolish(window));

        // Far finer than possible.
        tool.rebuildPrecision = 0.0001;
        verify(tool.rebuildPrecision > 0.0001);
        verify(tool.rebuildPrecision < usual);
        verify(tool.rebuildNote.startsWith("This is the finest"), tool.rebuildNote);
        // Possible, but more than any computer has free.
        tool.rebuildPrecision *= 1.5;
        verify(tool.rebuildNote.includes("is free"), tool.rebuildNote);
        mouseClick(findChild(window, "rebuildAutomatic"));
        fuzzyCompare(tool.rebuildPrecision, usual, 1e-9);

        mouseClick(field);
        tryCompare(field, "activeFocus", true);
        field.selectAll();
        for (const key of "3")
            keyClick(key);
        keyClick(Qt.Key_Return);
        fuzzyCompare(tool.rebuildPrecision, 3, 1e-9);
        const button = findChild(window, "repairRebuild");
        mouseClick(button);
        tryCompare(tool, "state", done, 30000);
        compare(view.document.undoName, "Rebuild");
        compare(button.text, "Rebuild Again");
        fuzzyCompare(tool.rebuildPrecision, 3, 1e-9);

        // The next one takes its place, so there is one step to undo.
        tool.rebuildPrecision = 2;
        verify(waitForPolish(window));
        mouseClick(button);
        tryCompare(tool, "state", done, 30000);
        fuzzyCompare(tool.rebuildPrecision, 2, 1e-9);
        compare(view.document.undoName, "Rebuild");
        view.document.undo();
        compare(tool.state, idle);
        compare(view.document.undoName, undo);
    }

    function test_the_limit_can_be_set() {
        const window = createTemporaryObject(mainComponent, testCase);
        const dialog = findChild(window, "settingsDialog");
        dialog.open();
        tryCompare(dialog, "opened", true);
        const box = findChild(window, "repairMemoryBox");
        verify(!box.enabled);
        const check = findChild(window, "repairMemoryLimitBox");
        check.toggle();
        check.toggled();
        verify(UserSettings.repairMemoryMib >= 256);
        verify(box.enabled);
        check.toggle();
        check.toggled();
        compare(UserSettings.repairMemoryMib, 0);
        UserSettings.repairMemoryMib = 1;
        compare(UserSettings.repairMemoryMib, 256);
    }
}
