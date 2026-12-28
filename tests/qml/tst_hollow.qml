import QtQuick
import QtQuick.Controls
import QtTest
import App

// Hollowing an object, with drain holes.
TestCase {
    id: testCase

    name: "Hollow"
    when: windowShown
    width: 900
    height: 500
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: toolComponent

        HollowTool {}
    }

    Component {
        id: viewComponent

        Viewport {
            width: 400
            height: 300
            backgroundColor: "white"
            gridColor: "white"
            objectColor: "red"
        }
    }

    Component {
        id: barComponent

        HollowBar {
            y: 310
        }
    }

    function make(): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            hollowTool: tool
        });
        view.trigger("insert.box");
        view.trigger("view.top");
        view.trigger("edit.hollow");
        verify(tool.isActive);
        return [model, view, tool];
    }

    // In cubic millimeters.
    function removed(tool: HollowTool): double {
        const [, number, unit] = tool.summary.match(/([\d.,]+) (cm³|mm³)/);
        return Number.fromLocaleString(Qt.locale(), number) * (unit === "cm³" ? 1000 : 1);
    }

    function test_shows_the_result_and_applies_it_as_one_step() {
        const [model, , tool] = make();
        verify(!tool.canApply && tool.isWorking);
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        // A box of 20 mm with walls of 2 mm.
        verify(Math.abs(removed(tool) - 4096) < 30, tool.summary);
        compare(model.undoName, "Add Box");
        tool.apply();
        compare(model.undoName, "Hollow");
        verify(!tool.isActive);
        compare(model.selectedCount, 1);
        // Mulciber's own cavity is a solid too, and can be hollowed no further.
        tool.isActive = true;
        tryVerify(() => tool.problem !== "");
        verify(!tool.canApply && !tool.isWorking);
    }

    function test_the_wall_can_be_changed_while_it_works() {
        const [, , tool] = make();
        tool.wall = 1;
        tool.wall = 4;
        tryVerify(() => tool.canApply);
        verify(Math.abs(removed(tool) - 12 * 12 * 12) < 20, tool.summary);
        tool.wall = 10;
        tryVerify(() => tool.problem !== "");
        verify(!tool.canApply && !tool.canDrain);
        tool.wall = 3;
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
    }

    function test_clicks_add_drain_holes() {
        const [model, view, tool] = make();
        tryVerify(() => tool.canApply);
        mouseClick(view, 200, 150);
        compare(tool.drainCount, 1);
        verify(!tool.canApply);
        tryVerify(() => tool.canApply);
        tool.addDrainAtBottom();
        compare(tool.drainCount, 2);
        tool.removeLastDrain();
        compare(tool.drainCount, 1);
        // Beside the object.
        mouseClick(view, 5, 5);
        compare(tool.drainCount, 1);
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.undoName, "Hollow");
        tool.isActive = true;
        compare(tool.drainCount, 0);
    }

    function test_needs_one_object() {
        const [model, view, tool] = make();
        tryVerify(() => tool.canApply);
        view.trigger("insert.sphere");
        tryVerify(() => tool.canApply);
        model.selectAll();
        verify(tool.problem !== "" && !tool.canApply && !tool.isWorking);
        model.undo();
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_the_bar() {
        const [, , tool] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const text = findChild(bar, "hollowText") as Label;
        const apply = findChild(bar, "hollowApply");
        const remove = findChild(bar, "hollowRemoveDrain");
        verify(!apply.enabled && !remove.enabled);
        tryVerify(() => apply.enabled);
        verify(text.text.startsWith(tool.summary));
        const wall = findChild(bar, "hollowWall") as TextField;
        testCase.Window.window.requestActivate();
        tryCompare(testCase.Window.window, "active", true);
        wall.forceActiveFocus();
        verify(bar.hasKeyboard);
        wall.selectAll();
        keyClick(Qt.Key_3);
        keyClick(Qt.Key_Return);
        compare(tool.wall, 3);
        tryVerify(() => apply.enabled);
        waitForItemPolished(bar);
        verify(bar.width <= testCase.width, `${bar.width} is too wide`);
        mouseClick(findChild(bar, "hollowDrainBottom"));
        verify(remove.enabled);
        mouseClick(remove);
        verify(!remove.enabled);
        tryVerify(() => apply.enabled);
        mouseClick(apply);
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
