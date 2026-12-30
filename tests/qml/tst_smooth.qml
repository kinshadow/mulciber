import QtQuick
import QtQuick.Controls
import QtTest
import App

// Objects with a more even surface.
TestCase {
    id: testCase

    name: "Smooth"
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

        SmoothTool {}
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

        SmoothBar {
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
            smoothTool: tool
        });
        view.trigger("insert.sphere");
        view.trigger("edit.smooth");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function moved(tool: SmoothTool): real {
        const [, number] = tool.summary.match(/up to (\S+) mm/);
        return Number.fromLocaleString(Qt.locale(), number);
    }

    function test_shows_the_result_and_applies_it_as_one_step() {
        const [model, view, tool] = make();
        verify(!tool.canApply && tool.isWorking);
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        const weak = moved(tool);
        verify(weak > 0);
        tool.strength = 60;
        verify(!tool.canApply);
        tryVerify(() => tool.canApply);
        verify(moved(tool) > weak, tool.summary);
        compare(model.undoName, "Add Sphere");
        tool.apply();
        verify(!tool.isActive);
        compare(model.undoName, "Smooth Surface");
        compare(model.selectedCount, 1);
        // For the next objects too.
        view.trigger("edit.smooth");
        compare(tool.strength, 60);
        tool.strength = 1000;
        compare(tool.strength, 100);
        tool.isActive = false;
        model.undo();
        compare(model.undoName, "Add Sphere");
    }

    function test_follows_the_selection() {
        const [model, view, tool] = make();
        tryVerify(() => tool.canApply);
        verify(!tool.summary.includes("few"), tool.summary);
        model.clearSelection();
        verify(tool.problem !== "" && !tool.canApply && !tool.isWorking);
        view.trigger("insert.box");
        tryVerify(() => tool.summary !== "");
        compare(tool.problem, "");
        verify(tool.summary.includes("only a few triangles"), tool.summary);
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_the_bar() {
        const [, , tool] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const text = findChild(bar, "smoothText") as Label;
        const apply = findChild(bar, "smoothApply");
        const slider = findChild(bar, "smoothSlider") as Slider;
        const strength = findChild(bar, "smoothStrength") as TextField;
        testCase.Window.window.requestActivate();
        tryCompare(testCase.Window.window, "active", true);
        compare(slider.value, 25);
        waitForItemPolished(bar);
        mouseClick(slider, slider.width / 2, slider.height / 2);
        verify(tool.strength > 45 && tool.strength < 56, tool.strength);
        verify(!bar.hasKeyboard);
        strength.forceActiveFocus();
        verify(bar.hasKeyboard);
        strength.selectAll();
        keyClick(Qt.Key_4);
        keyClick(Qt.Key_0);
        keyClick(Qt.Key_Return);
        compare(tool.strength, 40);
        compare(slider.value, 40);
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
