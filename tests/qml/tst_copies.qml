import QtQuick
import QtTest
import App

// Several copies at once.
TestCase {
    id: testCase

    name: "Copies"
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

        CopyTool {}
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

        CopiesBar {
            y: 310
        }
    }

    function near(actual: double, expected: double, tolerance = 0.01) {
        verify(Math.abs(actual - expected) <= tolerance, `${actual} is not ${expected}`);
    }

    // One object in the middle, 20 mm wide, seen from above, with the tool on.
    function make(shape: string): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            copyTool: tool
        });
        view.trigger("edit.copies");
        verify(!tool.isActive);
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("edit.copies");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_rows() {
        const [model, view, tool] = make("box");
        tool.countX = 3;
        tool.countY = 2;
        tool.gapY = 1;
        verify(tool.canApply);
        // So far, they are only shown.
        compare(model.undoName, "Add Box");
        tool.apply();
        compare(model.undoName, "Make Copies");
        verify(!tool.isActive);
        compare(model.selectedCount, 6);
        near(model.selectionSize[0], 70);
        near(model.selectionSize[1], 41);
        model.undo();
        model.selectAll();
        compare(model.selectedCount, 1);
        // The numbers are still there.
        view.trigger("edit.copies");
        compare(tool.countX, 3);
        tool.countX = 1;
        tool.countY = 1;
        verify(!tool.canApply);
        compare(tool.problem, "");
        tool.countX = 1000;
        tool.countY = 2;
        verify(!tool.canApply && tool.problem !== "");
        model.clearSelection();
        verify(!tool.isActive);
    }

    function test_a_circle() {
        const [model, view, tool] = make("box");
        tool.pattern = 1;
        // The corners of six boxes that turn along don't meet.
        compare(tool.count, 6);
        verify((tool.radius - 10) * Math.tan(Math.PI / 6) > 10);
        tool.count = 4;
        tool.radius = 30;
        tool.turnsAlong = false;
        const x = model.selectionPosition[0];
        const y = model.selectionPosition[1];
        tool.apply();
        compare(model.selectedCount, 4);
        near(model.selectionSize[0], 80);
        near(model.selectionSize[1], 80);
        near(model.selectionSize[2], 20);
        // The original is at the right.
        near(model.selectionPosition[0], x - 30);
        near(model.selectionPosition[1], y);
    }

    function test_goes_around_what_was_clicked() {
        const [model, view, tool] = make("cylinder");
        tool.pattern = 1;
        tool.count = 2;
        const x = model.selectionPosition[0];
        model.duplicateSelection();
        const distance = model.selectionPosition[0] - x;
        verify(tool.isActive && distance > 20);
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlace);
        // The other one is still the selected one.
        compare(model.selectedCount, 1);
        tool.apply();
        compare(model.selectedCount, 2);
        near(model.selectionSize[0], 2 * distance + 20, 0.1);
        near(model.selectionPosition[0], x, 0.05);
    }

    function test_mirrored_copies() {
        const [model, view, tool] = make("box");
        tool.pattern = 2;
        tool.side = 1;
        tool.mirrorGap = 4;
        const x = model.selectionPosition[0];
        tool.apply();
        compare(model.undoName, "Mirrored Copy");
        compare(model.selectedCount, 2);
        near(model.selectionSize[0], 44);
        near(model.selectionPosition[0], x - 12);
        model.undo();
        model.selectAll();

        view.trigger("edit.copies");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlace);
        tool.back();
        verify(tool.isActive && !tool.hasPlace);
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlace);
        // At its own top.
        tool.apply();
        near(model.selectionSize[2], 40);
    }

    function test_the_bar_has_the_numbers() {
        const [model, view, tool] = make("box");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const field = findChild(bar, "copiesCountX");
        waitForItemPolished(bar);
        mouseClick(field);
        verify(bar.hasKeyboard);
        field.selectAll();
        keyClick(Qt.Key_4);
        keyClick(Qt.Key_Return);
        compare(tool.countX, 4);
        // What is out of range is shown as it was taken.
        field.selectAll();
        for (const key of "5000")
            keyClick(key);
        keyClick(Qt.Key_Return);
        compare(tool.countX, 1000);
        verify(!field.text.includes("5"));
        tool.countX = 2;
        compare(field.text, "2");
        tool.pattern = 1;
        verify(!field.visible && findChild(bar, "copiesRadius").visible);
        tool.pattern = 2;
        verify(!findChild(bar, "copiesRadius").visible && findChild(bar, "copiesMirrorGap").visible);
        verify(findChild(bar, "copiesHint").text.includes("flat face"));
        waitForItemPolished(bar);
        mouseClick(findChild(bar, "copiesApply"));
        compare(model.undoName, "Mirrored Copy");
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
