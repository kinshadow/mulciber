import QtQuick
import QtQuick.Controls
import QtTest
import App

// Objects that are larger or smaller by an exact distance.
TestCase {
    id: testCase

    name: "Offset"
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

        OffsetTool {}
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

        OffsetBar {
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
            offsetTool: tool
        });
        view.trigger("insert.box");
        view.trigger("edit.offset");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_shows_the_result_and_applies_it_as_one_step() {
        const [model, view, tool] = make();
        verify(!tool.canApply && tool.isWorking);
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        verify(tool.summary.includes("0.4"), tool.summary);
        verify(tool.summary.includes("larger"), tool.summary);
        const width = model.selectionSize[0];
        tool.distance = 1.5;
        verify(!tool.canApply);
        tryVerify(() => tool.canApply);
        compare(model.undoName, "Add Box");
        tool.apply();
        verify(!tool.isActive);
        compare(model.undoName, "Grow");
        fuzzyCompare(model.selectionSize[0], width + 3, 1e-4);
        // For the next objects too.
        view.trigger("edit.offset");
        compare(tool.distance, 1.5);
        tool.shrinks = true;
        tryVerify(() => tool.canApply);
        verify(tool.summary.includes("smaller"), tool.summary);
        tool.apply();
        compare(model.undoName, "Shrink");
        fuzzyCompare(model.selectionSize[0], width, 1e-4);
    }

    function test_says_when_nothing_would_be_left() {
        const [, , tool] = make();
        tool.shrinks = true;
        tool.distance = 500;
        tryVerify(() => tool.problem !== "");
        verify(tool.problem.includes("smaller distance"), tool.problem);
        verify(!tool.canApply);
        tool.distance = 0;
        verify(tool.distance > 0);
        tryVerify(() => tool.canApply);
    }

    function test_the_bar() {
        const [model, , tool] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const window = testCase.Window.window;
        const text = findChild(bar, "offsetText") as Label;
        const grow = findChild(bar, "offsetGrow") as RadioButton;
        const shrink = findChild(bar, "offsetShrink") as RadioButton;
        const field = findChild(bar, "offsetDistance") as TextField;
        window.requestActivate();
        tryCompare(window, "active", true);
        verify(grow.checked && !shrink.checked);
        tryVerify(() => tool.canApply);
        waitForPolish(window);
        mouseClick(shrink);
        verify(tool.shrinks && shrink.checked && !grow.checked);
        tryVerify(() => tool.canApply);
        compare(text.text, tool.summary);
        waitForPolish(window);
        mouseClick(field);
        field.selectAll();
        keyClick("3");
        verify(bar.hasKeyboard);
        keyClick(Qt.Key_Return);
        compare(tool.distance, 3);
        tryVerify(() => tool.canApply);
        waitForPolish(window);
        mouseClick(findChild(bar, "offsetApply"));
        compare(model.undoName, "Shrink");
        bar.destroy();
        wait(0);
    }
}
