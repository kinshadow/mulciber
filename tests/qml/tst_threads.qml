import QtQuick
import QtTest
import App

// Screw threads.
TestCase {
    id: testCase

    name: "Threads"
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

        ThreadTool {}
    }

    Component {
        id: solidToolComponent

        SolidTool {}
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

        ThreadBar {
            y: 310
        }
    }

    // One object in the middle, with the tool on.
    function make(shape: string, side: string): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            threadTool: tool
        });
        view.trigger("insert." + shape);
        view.trigger("view." + side);
        view.trigger("edit.thread");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function cut(model: DocumentModel, view: Viewport) {
        const solid = createTemporaryObject(solidToolComponent, testCase, {
            document: model
        });
        view.solidTool = solid;
        view.trigger("edit.cut_holes");
        tryVerify(() => solid.canApply);
        solid.apply();
        verify(!model.hasHoles);
    }

    function test_a_face_gets_a_hole_with_a_thread() {
        const [model, view, tool] = make("box", "top");
        tool.size = "M8";
        tool.isInMiddle = true;
        verify(!tool.canApply);
        mouseClick(view, 210, 160);
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        verify(!tool.isOnWall);
        // So far, it is only shown.
        compare(model.undoName, "Add Box");
        tool.apply();
        compare(model.undoName, "Add Thread");
        verify(model.hasHoles);
        verify(tool.isActive && !tool.hasPlace);
        compare(tool.size, "M8");
        cut(model, view);
        fuzzyCompare(model.selectionSize[2], 20, 0.001);
    }

    function test_a_face_gets_a_screw() {
        const [model, view, tool] = make("box", "top");
        tool.isOutside = true;
        verify(!tool.hasEnd);
        tool.length = 12;
        mouseClick(view, 200, 150);
        tryVerify(() => tool.canApply);
        tool.apply();
        verify(!model.hasHoles);
        fuzzyCompare(model.selectionSize[2], 32, 0.001);
    }

    function test_a_pin_becomes_a_screw_of_the_nearest_size() {
        const [model, view, tool] = make("cylinder", "front");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlace);
        verify(tool.isOnWall && tool.isOutside && tool.canApply, tool.problem);
        compare(tool.size, "M20");
        tool.size = "M30";
        verify(!tool.canApply);
        verify(tool.problem.includes("too thin"), tool.problem);
        tool.size = "M20";
        tool.length = 8;
        compare(tool.end, 2);
        verify(tool.canApply);
        tool.apply();
        cut(model, view);
        fuzzyCompare(model.selectionSize[2], 20, 0.001);
    }

    function test_typed_numbers_are_a_size_of_their_own() {
        const [, view, tool] = make("box", "top");
        compare(tool.size, "M6");
        tool.pitch = 1.5;
        compare(tool.size, "");
        // The grooves can't be deeper than the screw.
        tool.pitch = 50;
        verify(tool.pitch < 6);
        mouseClick(view, 200, 150);
        tryVerify(() => tool.canApply);
        tool.size = "1/4-20";
        fuzzyCompare(tool.width, 6.35, 1e-6);
        fuzzyCompare(tool.pitch, 1.27, 1e-6);
        tool.isLeftHanded = true;
        verify(tool.canApply);
        view.trigger("select.clear");
        verify(tool.isActive && !tool.hasPlace);
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_a_round_surface_gets_a_hole_but_no_screw() {
        const [, view, tool] = make("sphere", "top");
        mouseClick(view, 220, 160);
        tryVerify(() => tool.canApply);
        tool.isOutside = true;
        verify(!tool.canApply);
        verify(tool.problem.includes("too small"), tool.problem);
    }

    function test_the_bar_shows_what_can_be_chosen() {
        const [, view, tool] = make("box", "top");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        waitForPolish(testCase.Window.window);
        verify(bar.width < testCase.width, `${bar.width}`);
        const length = findChild(bar, "threadLength");
        verify(!length.visible);
        tool.end = 2;
        verify(length.visible);
        verify(!findChild(bar, "threadApply").enabled);
        mouseClick(view, 200, 150);
        tryVerify(() => findChild(bar, "threadApply").enabled);
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(bar, "threadLeftBox"));
        verify(tool.isLeftHanded);
        mouseClick(findChild(bar, "threadApply"));
        verify(!tool.hasPlace);
        bar.destroy();
        wait(0);
    }
}
