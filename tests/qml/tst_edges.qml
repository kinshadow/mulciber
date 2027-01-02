import QtQuick
import QtQuick.Controls
import QtTest
import App

// Rounding and beveling edges.
TestCase {
    id: testCase

    name: "Edges"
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

        EdgeTool {}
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

        EdgeBar {
            y: 310
        }
    }

    // One object in the middle, seen from above, with the tool on.
    function make(shape: string): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            edgeTool: tool
        });
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("edit.round_edges");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_rounds_all_edges_around_a_face_that_was_clicked() {
        const [model, view, tool] = make("box");
        verify(!tool.hasEdges && !tool.canApply);
        mouseClick(view, 200, 150);
        tryVerify(() => tool.canApply);
        // Four of 20 mm.
        verify(tool.summary.includes("80"), tool.summary);
        // So far, it is only shown.
        compare(model.undoName, "Add Box");
        tool.apply();
        compare(model.undoName, "Round Edges");
        verify(tool.isActive && !tool.hasEdges && !tool.canApply);
        // The faces beside them are still there.
        mouseClick(view, 200, 150);
        tryVerify(() => tool.problem !== "");
        model.undo();
        tool.isBevel = true;
        mouseClick(view, 200, 150);
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.undoName, "Bevel Edges");
    }

    function test_edges_are_clicked_one_by_one() {
        const [, view, tool] = make("box");
        // Find the right edge of the top from the middle on.
        let x = 200;
        mouseClick(view, x, 150);
        tryVerify(() => tool.canApply);
        tool.back();
        verify(tool.isActive && !tool.hasEdges);
        for (x = 210; x < 400; ++x) {
            mouseClick(view, x, 150);
            if (!tool.hasEdges)
                fail("The edge was not found.");
            if (tool.summary.startsWith("20"))
                break;
            tool.back();
        }
        tryVerify(() => tool.canApply);
        // The one across joins it, and another click on the first lets go of it.
        mouseClick(view, 400 - x, 150);
        verify(tool.summary.startsWith("40"), tool.summary);
        mouseClick(view, x, 150);
        verify(tool.summary.startsWith("20"), tool.summary);
        tool.chooseAll();
        verify(tool.summary.startsWith("240"), tool.summary);
        tryVerify(() => tool.canApply);
        tool.back();
        verify(!tool.hasEdges);
        tool.back();
        verify(!tool.isActive);
    }

    function test_says_when_there_is_too_little_room() {
        const [, view, tool] = make("cylinder");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.canApply);
        tool.size = 30;
        tryVerify(() => tool.problem !== "");
        verify(tool.problem.includes("room"), tool.problem);
        verify(!tool.canApply);
        tool.size = 3;
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        tool.size = 0;
        verify(tool.size > 0);
    }

    function test_says_when_there_are_no_edges() {
        const [model, view, tool] = make("sphere");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.problem !== "");
        verify(!tool.hasEdges);
        model.clearSelection();
        verify(!tool.canChooseAll);
        model.selectAll();
        verify(tool.canChooseAll);
    }

    function test_the_bar() {
        const [model, , tool] = make("box");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const window = testCase.Window.window;
        const text = findChild(bar, "edgeText") as Label;
        const bevel = findChild(bar, "edgeBevel") as RadioButton;
        const field = findChild(bar, "edgeSize") as TextField;
        window.requestActivate();
        tryCompare(window, "active", true);
        verify(text.text !== "");
        waitForPolish(window);
        mouseClick(findChild(bar, "edgeAll"));
        tryVerify(() => tool.canApply);
        compare(text.text, tool.summary);
        waitForPolish(window);
        mouseClick(bevel);
        verify(tool.isBevel && bevel.checked);
        waitForPolish(window);
        mouseClick(field);
        field.selectAll();
        keyClick("3");
        verify(bar.hasKeyboard);
        keyClick(Qt.Key_Return);
        compare(tool.size, 3);
        tryVerify(() => tool.canApply);
        waitForPolish(window);
        mouseClick(findChild(bar, "edgeApply"));
        compare(model.undoName, "Bevel Edges");
        bar.destroy();
        wait(0);
    }
}
