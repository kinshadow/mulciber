import QtQuick
import QtQuick.Controls
import QtTest
import App

// Drawing flat shapes, and making solids of them.
TestCase {
    id: testCase

    name: "Outline"
    when: windowShown
    width: 900
    height: 700
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: toolComponent

        OutlineTool {}
    }

    Component {
        id: barComponent

        OutlineBar {}
    }

    Component {
        id: viewComponent

        Viewport {
            width: 600
            height: 500
            backgroundColor: "white"
            gridColor: "white"
            objectColor: "blue"
        }
    }

    function init() {
        // A pixel is almost a millimeter here.
        UserSettings.snapDistance = 5;
    }

    function cleanup() {
        UserSettings.useDefaults();
    }

    function near(actual: double, expected: double, tolerance = 0.01) {
        verify(Math.abs(actual - expected) <= tolerance, `${actual} is not ${expected}`);
    }

    function nearAll(actual: var, expected: list<double>, tolerance = 0.01) {
        compare(actual.length, expected.length);
        expected.forEach((value, i) => near(actual[i], value, tolerance));
    }

    function make(): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            outlineTool: tool
        });
        waitForRendering(view);
        return [model, view, tool];
    }

    // Starts, and returns a function that clicks a place of the plane, from the numbers of two places
    // that were drawn.
    function start(view: Viewport, tool: OutlineTool): var {
        view.trigger("insert.outline");
        verify(tool.isActive);
        return calibrated(view, tool);
    }

    function calibrated(view: Viewport, tool: OutlineTool): var {
        tool.pen = OutlineTool.Rectangle;
        // Alt turns snapping off, so the numbers are exact.
        mouseClick(view, 200, 300, Qt.LeftButton, Qt.AltModifier);
        mouseClick(view, 400, 200, Qt.LeftButton, Qt.AltModifier);
        compare(tool.shape, OutlineTool.RectangleShape);
        const [x, y, width, height] = [tool.x, tool.y, tool.width, tool.height];
        tool.undo();
        verify(!tool.hasShapes);
        return (across, up) => Qt.point(200 + (across - x) / width * 200, 300 - (up - y) / height * 100);
    }

    function click(view: Viewport, place: point) {
        mouseClick(view, place.x, place.y);
    }

    // The system may say in between that its own pointer has left the view, so this moves again until
    // the tool has seen it. `size` is what it then shows.
    function pointAt(view: Viewport, tool: OutlineTool, place: point, size: double) {
        tryVerify(() => {
            mouseMove(view, place.x, place.y);
            return Math.abs(tool.drawnSize - size) <= 0.01;
        }, 5000, `${tool.drawnSize} is not ${size}`);
    }

    function test_a_rectangle_with_a_hole_becomes_a_plate() {
        const [model, view, tool] = make();
        const at = start(view, tool);
        click(view, at(100, 100));
        verify(tool.isDrawing && !tool.hasShapes);
        pointAt(view, tool, at(140, 120), 40);
        compare(tool.drawnKind, OutlineTool.DrawnRectangle);
        near(tool.drawnSecondSize, 20);
        click(view, at(140, 120));
        verify(!tool.isDrawing && tool.hasShapes && !tool.isHole);
        // Exact numbers keep the lower left corner.
        tool.width = 50;
        tool.corner = 3;
        nearAll([tool.x, tool.y, tool.width, tool.height], [100, 100, 50, 20]);
        tool.pen = OutlineTool.Circle;
        click(view, at(120, 110));
        click(view, at(125, 110));
        compare(tool.shape, OutlineTool.CircleShape);
        verify(tool.isHole);
        near(tool.width, 10);
        tool.isMaking = true;
        verify(tool.canApply);
        compare(model.objectCount, 0);
        tool.depth = 4;
        tool.apply();
        verify(!tool.isActive);
        compare(model.objectCount, 1);
        compare(model.undoName, "Add Outline");
        nearAll(model.selectionSize, [50, 20, 4]);
        nearAll([model.selectionPosition[0], model.selectionPosition[1]], [125, 110]);
        verify(model.hasOutline);
        model.undo();
        compare(model.objectCount, 0);
    }

    function test_lines_and_arcs_make_one_shape() {
        const [model, view, tool] = make();
        const at = start(view, tool);
        tool.pen = OutlineTool.Line;
        click(view, at(100, 100));
        click(view, at(130, 100));
        pointAt(view, tool, at(130, 110), 10);
        compare(tool.drawnKind, OutlineTool.DrawnLine);
        near(tool.drawnSecondSize, 90);
        // The other pen goes on with the same shape.
        tool.pen = OutlineTool.Arc;
        click(view, at(130, 120));
        compare(tool.drawnKind, OutlineTool.DrawnArc);
        click(view, at(140, 110));
        tool.pen = OutlineTool.Line;
        click(view, at(100, 120));
        tool.finishPath();
        compare(tool.shape, OutlineTool.PathShape);
        tool.isMaking = true;
        tool.apply();
        nearAll(model.selectionSize, [40, 20, 10], 0.05);
    }

    function test_undo_takes_back_one_corner_at_a_time() {
        const [, view, tool] = make();
        const at = start(view, tool);
        verify(tool.canRedo);
        tool.pen = OutlineTool.Line;
        click(view, at(100, 100));
        click(view, at(120, 100));
        tool.finishPath();
        verify(tool.isDrawing && tool.problem !== "");
        click(view, at(120, 120));
        tool.undo();
        pointAt(view, tool, at(120, 130), 30);
        tool.undo();
        tool.undo();
        verify(!tool.isDrawing && !tool.canUndo);
        tool.pen = OutlineTool.Rectangle;
        mouseDrag(view, at(100, 100).x, at(100, 100).y, 100, -50);
        verify(tool.hasShapes);
        tool.width = 11;
        view.trigger("edit.delete");
        verify(!tool.hasShapes);
        tool.undo();
        tool.pen = OutlineTool.Select;
        click(view, at(103, 103));
        near(tool.width, 11);
        tool.undo();
        click(view, at(103, 103));
        verify(tool.width > 11);
        tool.redo();
        click(view, at(103, 103));
        near(tool.width, 11);
    }

    function test_corners_and_shapes_are_dragged() {
        const [, view, tool] = make();
        const at = start(view, tool);
        click(view, at(100, 100));
        click(view, at(140, 120));
        tool.pen = OutlineTool.Select;
        const drag = (from, to) => {
            mousePress(view, from.x, from.y);
            mouseMove(view, (from.x + to.x) / 2, (from.y + to.y) / 2);
            mouseMove(view, to.x, to.y);
            mouseRelease(view, to.x, to.y);
        };
        drag(at(140, 120), at(150, 130));
        nearAll([tool.x, tool.y, tool.width, tool.height], [100, 100, 50, 30]);
        drag(at(120, 115), at(130, 125));
        nearAll([tool.x, tool.y, tool.width, tool.height], [110, 110, 50, 30]);
        // Each was one step.
        tool.undo();
        tool.undo();
        click(view, at(120, 110));
        nearAll([tool.x, tool.y, tool.width, tool.height], [100, 100, 40, 20]);
        // Beside everything, nothing is selected.
        click(view, at(160, 160));
        compare(tool.shape, OutlineTool.NoShape);
    }

    function test_numbers_of_a_path() {
        const [, view, tool] = make();
        const at = start(view, tool);
        tool.pen = OutlineTool.Line;
        [[100, 100], [130, 100], [130, 130], [100, 100]].forEach(place => click(view, at(place[0], place[1])));
        compare(tool.shape, OutlineTool.PathShape);
        tool.pen = OutlineTool.Select;
        click(view, at(130, 100));
        nearAll([tool.x, tool.y, tool.length, tool.angle, tool.radius], [130, 100, 30, 0, 0]);
        tool.length = 20;
        near(tool.x, 120);
        tool.angle = 90;
        nearAll([tool.x, tool.y], [100, 120]);
        tool.x = 125;
        near(tool.y, 120);
        tool.radius = 100;
        near(tool.radius, 100);
        tool.radius = 0;
        near(tool.radius, 0);
        tool.length = -3;
        verify(tool.length > 20);
    }

    function test_a_profile_is_turned_around_an_axis() {
        const [model, view, tool] = make();
        const at = start(view, tool);
        click(view, at(100, 100));
        click(view, at(110, 130));
        tool.isMaking = true;
        tool.use = OutlineTool.Turn;
        near(tool.axis, 0);
        tool.axis = 105;
        verify(!tool.canApply && tool.problem !== "");
        tool.axis = 90;
        verify(tool.canApply && tool.problem === "");
        tool.apply();
        nearAll(model.selectionSize, [40, 40, 30], 0.2);
        near(model.selectionPosition[2], 0);
        // Its drawing can be changed again.
        view.editOutline();
        verify(tool.isActive && tool.isEditing && !tool.isMaking && tool.hasShapes);
        tool.isMaking = true;
        compare(tool.use, OutlineTool.Turn);
        tool.turn = 180;
        tool.apply();
        compare(model.undoName, "Change Outline");
        compare(model.objectCount, 1);
        near(Math.min(model.selectionSize[0], model.selectionSize[1]), 20, 0.2);
    }

    function test_a_drawing_on_a_face_cuts_into_it() {
        const [model, view, tool] = make();
        view.trigger("insert.box");
        view.trigger("view.top");
        view.trigger("insert.outline");
        verify(!tool.isOnFace);
        tool.isMaking = true;
        verify(!tool.isMaking);
        tool.isChoosingFace = true;
        waitForRendering(view);
        // The box is in the middle of the plate, which is a little above the middle of the view.
        view.trigger("view.zoom_to_fit");
        mouseClick(view, view.width / 2, view.height / 2);
        tryVerify(() => tool.isOnFace);
        verify(!tool.isChoosingFace);
        const at = calibrated(view, tool);
        // Numbers count from the corner of the face, and its corners attract the pointer.
        const corner = at(0.2, 0.2);
        click(view, corner);
        click(view, at(5, 10));
        nearAll([tool.x, tool.y, tool.width, tool.height], [0, 0, 5, 10]);
        tool.isMaking = true;
        tool.use = OutlineTool.Cut;
        tool.depth = 3;
        tool.apply();
        compare(model.objectCount, 1);
        verify(model.hasHoles && model.hasOutline);
        // With what goes over the face, so that no skin is left.
        nearAll(model.selectionSize, [5, 10, 3.1]);
        view.editOutline();
        verify(tool.isOnFace);
        tool.isMaking = true;
        tool.use = OutlineTool.Raise;
        tool.apply();
        verify(!model.hasHoles && model.hasOutline);
        tool.isActive = false;
        // The drawing is in the file.
        const file = testFiles.url("outline.3mf");
        model.saveAs(file);
        tryVerify(() => !model.hasChanges);
        const other = createTemporaryObject(modelComponent, testCase);
        other.open(file);
        tryCompare(other, "objectCount", 1);
        other.selectAll();
        verify(!other.hasOutline);  // All of the object is selected, and not the part.
        testFiles.remove(file);
    }

    function test_escape_goes_back_and_keeps_the_drawing() {
        const [, view, tool] = make();
        const at = start(view, tool);
        click(view, at(100, 100));
        click(view, at(140, 120));
        tool.isMaking = true;
        view.trigger("select.clear");
        verify(!tool.isMaking && tool.isActive);
        click(view, at(150, 150));
        verify(tool.isDrawing);
        view.trigger("select.clear");
        verify(!tool.isDrawing && tool.hasShapes);
        view.trigger("select.clear");
        verify(tool.isActive && tool.problem !== "");
        view.trigger("view.zoom_to_fit");
        tool.isActive = false;
        verify(!tool.hasShapes);
        view.trigger("insert.outline");
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_without_snapping_places_are_exact() {
        const [, view, tool] = make();
        const at = start(view, tool);
        const from = at(102.3, 101.4);
        const to = at(142.1, 119.3);
        mouseClick(view, from.x, from.y, Qt.LeftButton, Qt.AltModifier);
        mouseClick(view, to.x, to.y, Qt.LeftButton, Qt.AltModifier);
        nearAll([tool.x, tool.y, tool.width, tool.height], [102.3, 101.4, 39.8, 17.9], 1);
        verify(Math.abs(tool.x - 100) > 1);
        tool.undo();
        click(view, from);
        click(view, to);
        nearAll([tool.x, tool.y, tool.width, tool.height], [100, 100, 40, 20]);
    }

    function test_the_bar() {
        const [, view, tool] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool,
            hasObjects: false,
            y: 510
        }) as OutlineBar;
        const at = start(view, tool);
        verify(!findChild(bar, "outlineOnFace").enabled);
        verify(!findChild(bar, "outlineNext").enabled);
        click(view, at(100, 100));
        pointAt(view, tool, at(140, 120), 40);
        compare(findChild(bar, "outlineHint").text, `${(40).toLocaleString(Qt.locale(), "f", 2)} mm × ${(20).toLocaleString(Qt.locale(), "f", 2)} mm`);
        click(view, at(140, 120));
        waitForPolish(testCase.Window.window);
        const field = findChild(bar, "outlineWidth") as TextField;
        field.forceActiveFocus();
        verify(bar.hasKeyboard);
        field.selectAll();
        keyClick(Qt.Key_6);
        keyClick(Qt.Key_Return);
        near(tool.width, 6);
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(bar, "outlineHole"));
        verify(tool.isHole);
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(bar, "outlineNext"));
        verify(tool.isMaking);
        // Only a hole, so nothing is left.
        verify(!findChild(bar, "outlineApply").enabled);
        compare(findChild(bar, "outlineHint").text, tool.problem);
        waitForPolish(testCase.Window.window);
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(bar, "outlineBack"));
        verify(!tool.isMaking);
        waitForPolish(testCase.Window.window);
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(bar, "outlineArc"));
        compare(tool.pen, OutlineTool.Arc);
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(bar, "closeOutlineBar"));
        verify(!tool.isActive);
        bar.destroy();  // Before its tool.
        wait(0);
    }
}
