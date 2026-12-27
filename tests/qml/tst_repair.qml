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
        verify(waitForItemPolished(list));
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

        verify(waitForItemPolished(bar));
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
        verify(waitForItemPolished(faults));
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
        verify(waitForItemPolished(findChild(window, "solidToolBar")));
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
        tryVerify(() => tool.state !== working, 30000);
        verify(tool.state === done || tool.report[0].includes("256.0 MB"));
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
