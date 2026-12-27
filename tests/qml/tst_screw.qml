import QtQuick
import QtTest
import App

// Holes for screws.
TestCase {
    id: testCase

    name: "Screw"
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

        ScrewTool {}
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

        ScrewBar {
            y: 310
        }
    }

    Component {
        id: solidToolComponent

        SolidTool {}
    }

    function near(actual: double, expected: double, tolerance = 0.01) {
        verify(Math.abs(actual - expected) <= tolerance, `${actual} is not ${expected}`);
    }

    // One object in the middle, seen from above, with the tool on.
    function make(shape: string): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            screwTool: tool
        });
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("insert.screw_hole");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_adds_a_hole_where_it_was_clicked() {
        const [model, view, tool] = make("box");
        verify(!tool.canApply);
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlace);
        verify(tool.canApply);
        compare(tool.problem, "");
        // So far, it is only shown.
        compare(model.undoName, "Add Box");
        verify(!model.hasHoles);
        tool.apply();
        compare(model.undoName, "Add Screw Hole");
        verify(model.hasHoles);

        // The next one can be placed with the same size.
        verify(tool.isActive && !tool.hasPlace);
        mouseClick(view, 230, 170);
        tryVerify(() => tool.hasPlace);
        view.trigger("select.clear");
        verify(tool.isActive && !tool.hasPlace);
        view.trigger("select.clear");
        verify(!tool.isActive);
        model.undo();
        verify(!model.hasHoles);
    }

    function test_the_hole_can_be_cut() {
        const [model, view, tool] = make("box");
        const solid = createTemporaryObject(solidToolComponent, testCase, {
            document: model
        });
        view.solidTool = solid;
        tool.kind = 2;
        tool.isInMiddle = true;
        mouseClick(view, 210, 160);
        tryVerify(() => tool.hasPlace);
        tool.apply();
        view.trigger("edit.cut_holes");
        verify(!tool.isActive);
        tryVerify(() => solid.canApply);
        solid.apply();
        verify(!model.hasHoles);
        fuzzyCompare(model.selectionSize[2], 20, 0.001);
    }

    function test_kinds_and_sizes_bring_their_numbers() {
        const [model, view, tool] = make("box");
        compare(tool.size, "M3");
        near(tool.holeWidth, 3.4);
        verify(!tool.hasHead);
        tool.kind = 2;
        near(tool.headWidth, 5.9);
        near(tool.headDepth, 3);
        tool.size = "M5";
        near(tool.holeWidth, 5.5);
        // Until another size is chosen, typed numbers stay.
        tool.holeWidth = 5.8;
        near(tool.holeWidth, 5.8);
        tool.end = 1;
        tool.size = "M4";
        near(tool.holeWidth, 4.5);
        compare(tool.end, 1);
        tool.size = "M12";
        // There is no usual insert of that size.
        tool.kind = 3;
        compare(tool.size, "M3");
        verify(!tool.sizes.includes("M12"));
        near(tool.holeWidth, 4);
        compare(tool.end, 2);
        near(tool.depth, 6.7);
        tool.kind = 4;
        near(tool.headWidth, 5.5);
        compare(tool.end, 0);
    }

    function test_says_what_does_not_fit() {
        const [model, view, tool] = make("box");
        tool.kind = 2;
        tool.depth = 2;
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlace);
        verify(tool.problem.includes("head"), tool.problem);
        tool.depth = 9;
        compare(tool.problem, "");
        tool.apply();
        // What was added is no face of the object.
        mouseClick(view, 200, 150);
        tryVerify(() => tool.problem !== "");
        verify(!tool.hasPlace && !tool.canApply);
    }

    function test_goes_into_round_walls_too() {
        const [model, view, tool] = make("cylinder");
        view.trigger("view.front");
        mouseClick(view, 215, 150);
        tryVerify(() => tool.hasPlace);
        compare(tool.problem, "");
        verify(tool.canApply);
        tool.apply();
        verify(model.hasHoles);
    }

    function test_the_allowance_is_remembered() {
        const [model, view, tool] = make("box");
        near(tool.allowance, 0.2);
        verify(tool.summary.includes("3.6"), tool.summary);
        tool.allowance = 0.5;
        verify(tool.summary.includes("3.9"), tool.summary);
        const other = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        near(other.allowance, 0.5);
        tool.allowance = 0.2;
    }

    function test_bar_sets_the_numbers() {
        const [model, view, tool] = make("box");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const hint = findChild(bar, "screwHint");
        verify(hint.text.startsWith("Click"));
        verify(!findChild(bar, "screwApply").enabled);
        verify(!findChild(bar, "screwHeadWidth").visible);
        tool.kind = 1;
        // The cone says how deep it goes.
        verify(findChild(bar, "screwHeadWidth").visible);
        verify(!findChild(bar, "screwHeadDepth").visible);
        tool.kind = 4;
        verify(findChild(bar, "screwHeadDepth").visible);
        compare(findChild(bar, "screwSizeBox").currentText, "M3");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlace);
        verify(waitForItemPolished(bar));
        const field = findChild(bar, "screwWidth");
        field.forceActiveFocus();
        verify(bar.hasKeyboard);
        field.selectAll();
        for (const key of "4.2")
            keyClick(key);
        keyClick(Qt.Key_Return);
        near(tool.holeWidth, 4.2);
        mouseClick(findChild(bar, "screwApply"));
        compare(model.undoName, "Add Screw Hole");
        mouseClick(findChild(bar, "screwBack"));
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
