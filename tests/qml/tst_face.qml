import QtQuick
import QtTest
import App

// Moving a flat face.
TestCase {
    id: testCase

    name: "Face"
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

        FaceTool {}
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

        FaceBar {
            y: 310
        }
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
            faceTool: tool
        });
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("edit.move_face");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_moves_the_face_that_was_clicked() {
        const [model, view, tool] = make("box");
        verify(!tool.hasFace && !tool.canApply);
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasFace);
        verify(!tool.canApply);
        tool.distance = 5;
        tryVerify(() => tool.canApply);
        // So far, it is only shown.
        compare(model.undoName, "Add Box");
        tool.apply();
        compare(model.undoName, "Move Face");
        verify(tool.isActive && !tool.hasFace);
        compare(tool.distance, 0);
        model.selectAll();
        near(model.selectionSize[2], 25);

        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasFace);
        tool.distance = -30;
        tryVerify(() => tool.problem !== "");
        verify(!tool.canApply);
        // Typing on brings it back, although the first one may still be running.
        tool.distance = -40;
        tool.distance = -10;
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        tool.distance = 0;
        verify(!tool.canApply && !tool.isWorking);
        tool.back();
        verify(tool.isActive && !tool.hasFace);
        tool.back();
        verify(!tool.isActive);
    }

    function test_the_arrow_of_the_face_can_be_dragged() {
        const [model, view, tool] = make("box");
        view.trigger("view.front");
        for (let i = 0; i < 6; ++i)
            view.trigger("camera.zoom_out");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasFace);
        // It points at the viewer, so look from the side.
        view.trigger("view.right");
        for (let i = 0; i < 6; ++i)
            view.trigger("camera.zoom_out");
        const arrow = view.handlePosition(2);
        verify(arrow.x > 0);
        mousePress(view, arrow.x, arrow.y);
        mouseMove(view, arrow.x - 20, arrow.y);
        mouseMove(view, arrow.x - 40, arrow.y);
        verify(tool.distance > 1, `${tool.distance}`);
        verify(view.dragText !== "");
        // In steps, as when moving objects.
        near(tool.distance, Math.round(tool.distance), 0.0001);
        mouseRelease(view, arrow.x - 40, arrow.y);
        compare(view.dragText, "");
        const distance = tool.distance;
        verify(view.handlePosition(2).x < arrow.x - 20);
        tryVerify(() => tool.canApply);
        tool.apply();
        model.selectAll();
        near(model.selectionSize[1], 20 + distance);
    }

    function test_only_flat_faces_of_what_may_change() {
        const [model, view, tool] = make("cylinder");
        view.trigger("view.front");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.problem !== "");
        verify(!tool.hasFace);
        verify(tool.problem.includes("flat"));
        view.trigger("view.top");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasFace);
        compare(tool.problem, "");
    }

    function test_the_bar_says_what_to_do() {
        const [model, view, tool] = make("box");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const hint = findChild(bar, "faceHint");
        const field = findChild(bar, "faceDistance");
        verify(hint.text.includes("Click"));
        verify(!field.visible && !findChild(bar, "faceApply").enabled);
        mouseClick(view, 200, 150);
        tryVerify(() => field.visible);
        waitForItemPolished(bar);
        mouseClick(field);
        verify(bar.hasKeyboard);
        field.selectAll();
        for (const key of "2.5")
            keyClick(key);
        keyClick(Qt.Key_Return);
        near(tool.distance, 2.5);
        tryVerify(() => findChild(bar, "faceApply").enabled);
        mouseClick(findChild(bar, "faceApply"));
        compare(model.undoName, "Move Face");
        mouseClick(findChild(bar, "faceBack"));
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
