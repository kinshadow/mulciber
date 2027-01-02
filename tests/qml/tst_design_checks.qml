import QtQuick
import QtTest
import App

// The work plane, checking fit, and the center of mass.
TestCase {
    id: testCase

    name: "DesignChecks"
    when: windowShown
    width: 900
    height: 600
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: planeComponent

        WorkPlaneTool {}
    }

    Component {
        id: fitComponent

        FitTool {}
    }

    Component {
        id: balanceComponent

        BalanceTool {}
    }

    Component {
        id: overhangComponent

        OverhangTool {}
    }

    Component {
        id: thinWallComponent

        ThinWallTool {}
    }

    Component {
        id: viewComponent

        Viewport {
            width: 400
            height: 300
            backgroundColor: "white"
            gridColor: "gray"
            objectColor: "blue"
            holeColor: "red"
            crossingColor: "lime"
            overhangColor: "red"
        }
    }

    Component {
        id: planeBarComponent

        WorkPlaneBar {
            y: 310
        }
    }

    Component {
        id: fitBarComponent

        FitBar {
            y: 310
            overlapColor: "red"
            nearColor: "lime"
        }
    }

    function cleanup() {
        UserSettings.designMode = false;
        UserSettings.snapsToGrid = false;
    }

    function near(actual: double, expected: double, tolerance = 0.01) {
        verify(Math.abs(actual - expected) <= tolerance, `${actual} is not ${expected}`);
    }

    // One box of 20 mm in the middle, with a tool for it.
    function make(component: Component, name: string): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(component, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        view[name] = tool;
        view.trigger("insert.box");
        return [model, view, tool];
    }

    function test_works_on_the_face_that_was_clicked() {
        const [model, view, tool] = make(planeComponent, "workPlaneTool");
        const y = model.selectionPosition[1];
        view.trigger("view.front");
        view.trigger("view.work_plane");
        verify(tool.isActive && !tool.hasPlane);
        mouseClick(view, 200, 150);
        tryVerify(() => tool.hasPlane);
        // Numbers are along the plane now: the box is behind it.
        near(model.selectionPosition[0], 0);
        near(model.selectionPosition[1], 0);
        near(model.selectionPosition[2], -20);
        view.trigger("insert.cylinder");
        near(model.selectionPosition[2], 0);
        model.moveSelectionTo(1, 4);
        near(model.selectionPosition[1], 4);
        near(model.selectionPosition[0], 0);
        tool.leavePlane();
        verify(!tool.isActive && !model.hasWorkPlane);
        // It lies in front of the box, and 4 mm higher than its middle.
        near(model.selectionPosition[1], y - 10 - model.selectionSize[1] / 2);
        near(model.selectionPosition[2], 14 - model.selectionSize[2] / 2);
    }

    function test_any_height_and_angle() {
        const [model, view, tool] = make(planeComponent, "workPlaneTool");
        const bar = createTemporaryObject(planeBarComponent, testCase, {
            tool: tool
        });
        view.trigger("view.work_plane");
        verify(!findChild(bar, "workPlaneHeight").visible);
        waitForItemPolished(bar);
        mouseClick(findChild(bar, "workPlaneOnGround"));
        verify(tool.hasPlane);
        near(model.selectionPosition[2], 0);
        const field = findChild(bar, "workPlaneHeight");
        waitForItemPolished(bar);
        mouseClick(field);
        verify(bar.hasKeyboard);
        field.selectAll();
        keyClick(Qt.Key_5);
        keyClick(Qt.Key_Return);
        near(tool.height, 5);
        near(model.selectionPosition[2], -5);
        tool.leanX = 45;
        near(model.selectionSize[2], 20 * Math.SQRT2);
        tool.leanX = 400;
        near(tool.leanX, 40);
        mouseClick(findChild(bar, "workPlaneDone"));
        verify(!tool.isActive && tool.hasPlane);
        bar.destroy();
        wait(0);
    }

    function test_the_grid_lies_on_the_plane() {
        const [model, view, tool] = make(planeComponent, "workPlaneTool");
        model.deleteSelection();
        view.trigger("view.front");
        waitForRendering(view);
        // From the front, the plate is only a line, so the upper half is empty.
        const count = () => {
            const image = grabImage(view);
            let lines = 0;
            for (let x = 100; x < 300; ++x)
                for (let y = 20; y < 100; y += 20)
                    lines += image.red(x, y) < 250 ? 1 : 0;
            return lines;
        };
        compare(count(), 0);
        tool.startOnGround();
        tool.leanX = 90;
        view.update();
        waitForRendering(view);
        verify(count() > 0);
    }

    function test_dragging_goes_to_the_grid_of_the_plane() {
        const [model, view, tool] = make(planeComponent, "workPlaneTool");
        tool.startOnGround();
        tool.turn = 45;
        UserSettings.snapsToGrid = true;
        view.trigger("view.top");
        const arrow = view.handlePosition(0);
        mousePress(view, arrow.x, arrow.y);
        mouseMove(view, arrow.x + 20, arrow.y - 20);
        mouseMove(view, arrow.x + 33, arrow.y - 33);
        mouseRelease(view, arrow.x + 33, arrow.y - 33);
        verify(model.selectionPosition[0] > 1);
        near(model.selectionPosition[1], 0);
    }

    function test_fit_follows_the_objects() {
        const [model, view, tool] = make(fitComponent, "fitTool");
        const bar = createTemporaryObject(fitBarComponent, testCase, {
            tool: tool
        });
        view.trigger("view.check_fit");
        verify(tool.isActive);
        tryVerify(() => !tool.isWorking);
        compare(tool.pairs.length, 0);
        const x = model.selectionPosition[0];
        const y = model.selectionPosition[1];
        view.trigger("insert.box");
        model.moveSelectionTo(0, x + 15);
        model.moveSelectionTo(1, y);
        tryVerify(() => !tool.isWorking && tool.pairs.length === 1);
        compare(tool.overlapCount, 1);
        verify(tool.pairs[0].includes("overlap by 2.00 cm³"), tool.pairs[0]);
        verify(findChild(bar, "fitList").visible);
        model.moveSelectionTo(0, x + 20.1);
        tryVerify(() => !tool.isWorking && tool.overlapCount === 0);
        verify(tool.pairs[0].includes("0.10 mm apart"), tool.pairs[0]);
        tool.gap = 0.05;
        tryVerify(() => !tool.isWorking && tool.pairs.length === 0);
        verify(findChild(bar, "fitText").text.includes("enough room"));
        view.trigger("view.check_fit");
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }

    function test_overlaps_are_marked_in_the_view() {
        const [model, view, tool] = make(fitComponent, "fitTool");
        model.duplicateSelection();
        model.undo();
        model.selectAll();
        const first = model.selectionPosition[0];
        model.duplicateSelection();
        model.moveSelectionTo(0, first + 10);
        model.clearSelection();
        view.trigger("view.top");
        view.trigger("view.zoom_to_fit");
        view.trigger("view.check_fit");
        tryVerify(() => tool.overlapCount === 1);
        view.update();
        waitForRendering(view);
        const image = grabImage(view);
        // In the middle, it is reddish, and beside that blue.
        verify(image.red(200, 150) > 60, `${image.pixel(200, 150)}`);
        verify(image.red(130, 150) < 30, `${image.pixel(130, 150)}`);
    }

    function test_marks_what_needs_support() {
        const [model, view, tool] = make(overhangComponent, "overhangTool");
        model.setPrimitiveSize(0, 40);
        model.setPrimitiveSize(1, 40);
        view.trigger("view.bottom");
        view.trigger("view.zoom_to_fit");
        const isMarked = () => {
            view.update();
            waitForRendering(view);
            // Beside the stripes, it is only red.
            const image = grabImage(view);
            // Not in the middle, where the handles are.
            const marked = [0, 1, 2, 3, 4, 5, 6, 7].filter(i => image.red(130 + i, 130) > image.blue(130 + i, 130));
            return marked.length > 2;
        };
        verify(!isMarked());
        view.trigger("view.overhangs");
        verify(tool.isActive);
        // It lies on the plate.
        tryVerify(() => !tool.isWorking);
        compare(tool.lines.length, 0);
        verify(!isMarked());
        model.moveSelectionTo(2, 5);
        tryVerify(() => !tool.isWorking && tool.lines.length === 1);
        verify(tool.lines[0].includes("16.00 cm²"), tool.lines[0]);
        verify(isMarked());
        // Mirroring turns triangles around, but not what is outside.
        view.trigger("arrange.mirror_x");
        verify(isMarked());
        // The top doesn't need any.
        view.trigger("view.top");
        verify(!isMarked());

        view.trigger("view.bottom");
        model.rotateSelection(0, 40);
        model.moveSelectionTo(2, 5);
        tryVerify(() => !tool.isWorking && tool.lines.length === 0);
        verify(!isMarked());
        UserSettings.overhangAngle = 45;
        compare(tool.lines.length, 1);
        verify(isMarked());
        view.trigger("view.overhangs");
        verify(!tool.isActive && !isMarked());
        UserSettings.overhangAngle = 200;
        compare(UserSettings.overhangAngle, 89);
        UserSettings.overhangAngle = 30;
    }

    function test_marks_thin_walls_and_follows_the_object() {
        const [model, view, tool] = make(thinWallComponent, "thinWallTool");
        model.setPrimitiveSize(0, 40);
        model.setPrimitiveSize(1, 40);
        view.trigger("view.top");
        view.trigger("view.zoom_to_fit");
        const isMarked = () => {
            view.update();
            waitForRendering(view);
            const image = grabImage(view);
            return [0, 1, 2, 3, 4, 5, 6, 7].every(i => image.red(130 + i, 130) > image.blue(130 + i, 130));
        };
        view.trigger("view.thin_walls");
        verify(tool.isActive);
        tryVerify(() => !tool.isWorking);
        compare(tool.lines.length, 0);
        verify(!isMarked());
        model.setPrimitiveSize(2, 0.5);
        tryVerify(() => !tool.isWorking && tool.lines.length === 1);
        verify(tool.lines[0].includes("0.5") && tool.lines[0].includes("32.00 cm²"), tool.lines[0]);
        verify(isMarked());
        // Only moved. The marks go with it.
        model.moveSelectionTo(0, model.selectionPosition[0] + 200);
        tryVerify(() => !tool.isWorking && tool.lines.length === 1);
        verify(!isMarked());
        view.trigger("view.zoom_to_fit");
        verify(isMarked());

        UserSettings.thinWall = 0.4;
        tryVerify(() => !tool.isWorking && tool.lines.length === 0);
        verify(!isMarked());
        UserSettings.thinWall = 0;
        compare(UserSettings.thinWall, 0.05);
        UserSettings.thinWall = 0.8;
        tryVerify(() => !tool.isWorking && tool.lines.length === 1);
        view.trigger("view.thin_walls");
        verify(!tool.isActive && !isMarked());
    }

    function test_warns_if_something_would_fall_over() {
        const [model, view, tool] = make(balanceComponent, "balanceTool");
        view.trigger("view.balance");
        tryVerify(() => !tool.isWorking && tool.lines.length === 2);
        compare(tool.fallingCount, 0);
        verify(tool.lines[0].includes("45.0°"), tool.lines[0]);
        verify(tool.lines[1].includes("Center of mass"), tool.lines[1]);
        model.rotateSelection(0, 30);
        tryVerify(() => !tool.isWorking && tool.lines[0].includes("doesn't stand"));
        model.settleSelection();
        tryVerify(() => !tool.isWorking && tool.fallingCount === 1);
        verify(tool.lines[0].includes("fall over"));
        model.selectAll();
        model.deleteSelection();
        view.trigger("insert.cylinder");
        model.rotateSelection(0, 90);
        model.settleSelection();
        tryVerify(() => !tool.isWorking && tool.lines[0].includes("stands badly"));
        view.trigger("view.balance");
        verify(!tool.isActive);
        compare(tool.lines.length, 0);
    }
}
