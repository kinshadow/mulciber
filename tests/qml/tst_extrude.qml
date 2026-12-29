import QtQuick
import QtQuick.Controls
import QtTest
import App

// Straight sides from a height to the plate.
TestCase {
    id: testCase

    name: "Extrude"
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

        ExtrudeTool {}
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

        ExtrudeBar {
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
            extrudeTool: tool
        });
        view.trigger("insert.sphere");
        view.trigger("edit.extrude_down");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_shows_the_result_and_applies_it_as_one_step() {
        const [model, view, tool] = make();
        verify(!tool.canApply && tool.isWorking);
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        fuzzyCompare(tool.lowest, 0, 0.001);
        fuzzyCompare(tool.highest, 20, 0.001);
        fuzzyCompare(tool.height, 2, 0.001);
        tool.height = 10;
        verify(!tool.canApply);
        tryVerify(() => tool.canApply);
        verify(tool.summary.includes("10"), tool.summary);
        tool.height = 1000;
        fuzzyCompare(tool.height, 20, 0.001);
        tryVerify(() => tool.problem !== "");
        verify(tool.problem.includes("below") && !tool.canApply, tool.problem);
        tool.height = -5;
        tryVerify(() => tool.summary !== "");
        verify(!tool.canApply, tool.summary);
        tool.height = 10;
        tryVerify(() => tool.canApply);
        tool.apply();
        verify(!tool.isActive);
        compare(model.undoName, "Extrude Down");
        compare(model.selectedCount, 1);
        model.undo();
        compare(model.undoName, "Add Sphere");
    }

    function test_follows_the_selection() {
        const [model, view, tool] = make();
        tool.height = 10;
        model.clearSelection();
        verify(tool.problem !== "" && !tool.canApply && !tool.isWorking);
        model.selectAll();
        fuzzyCompare(tool.height, 2, 0.001);
        tryVerify(() => tool.canApply);
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_the_bar() {
        const [, , tool] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const text = findChild(bar, "extrudeText") as Label;
        const apply = findChild(bar, "extrudeApply");
        const slider = findChild(bar, "extrudeSlider") as Slider;
        const height = findChild(bar, "extrudeHeight") as TextField;
        testCase.Window.window.requestActivate();
        tryCompare(testCase.Window.window, "active", true);
        waitForItemPolished(bar);
        mouseClick(slider, slider.width / 2, slider.height / 2);
        fuzzyCompare(tool.height, 10, 0.5);
        verify(!bar.hasKeyboard);
        height.forceActiveFocus();
        verify(bar.hasKeyboard);
        height.selectAll();
        keyClick(Qt.Key_4);
        keyClick(Qt.Key_Return);
        compare(tool.height, 4);
        compare(slider.value, 4);
        tryVerify(() => apply.enabled);
        compare(text.text, tool.summary);
        waitForItemPolished(bar);
        verify(bar.width <= testCase.width, `${bar.width} is too wide`);
        mouseClick(apply);
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
