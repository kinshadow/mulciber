import QtQuick
import QtQuick.Controls
import QtTest
import App

// Colors for objects, parts and faces.
TestCase {
    id: testCase

    name: "Color"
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

        ColorTool {}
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

        ColorBar {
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
            colorTool: tool
        });
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("edit.color");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_colors_objects_and_faces_that_are_clicked() {
        const [model, view, tool] = make("box");
        verify(tool.isFree);
        compare(tool.current, 1);
        mouseClick(view, 200, 150);
        compare(model.undoName, "Color Object");
        // The same again is no change.
        mouseClick(view, 200, 150);
        model.undo();
        compare(model.undoName, "Add Box");
        model.redo();

        tool.target = ColorTool.Face;
        tool.current = 4;
        mouseClick(view, 200, 150);
        tryVerify(() => model.undoName === "Color Face");
        verify(tool.isActive);
        tool.target = ColorTool.Part;
        tool.current = 2;
        mouseClick(view, 200, 150);
        compare(model.undoName, "Color Part");
        // Beside the object, nothing happens.
        tool.current = 3;
        mouseClick(view, 5, 5);
        compare(model.undoName, "Color Part");
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_says_when_painting_would_hide_the_color() {
        const [model, view, tool] = make("sphere");
        tool.target = ColorTool.Face;
        mouseClick(view, 200, 150);
        tryVerify(() => model.undoName === "Color Face");
        tool.target = ColorTool.Object;
        tool.current = 5;
        mouseClick(view, 200, 150);
        verify(tool.problem.includes("Keep painting"), tool.problem);
        compare(model.undoName, "Color Face");
        tool.keepsPainting = false;
        compare(tool.problem, "");
        mouseClick(view, 200, 150);
        compare(model.undoName, "Color Object");
    }

    function test_colors_the_selection() {
        const [model, view, tool] = make("box");
        view.trigger("insert.box");
        model.selectAll();
        tool.colorSelection();
        compare(model.undoName, "Color Objects");
        compare(model.selectedCount, 2);
        model.clearSelection();
        tool.current = 2;
        tool.colorSelection();
        compare(model.undoName, "Color Objects");
        model.undo();
        compare(model.undoName, "Add Box");
        model.lockSelection();
        model.selectAll();
        model.lockSelection();
        mouseClick(view, 200, 150);
        compare(tool.problem, "A copy of that object is locked.");
    }

    function test_projects_have_only_their_filaments() {
        const [model, view, tool] = make("box");
        tool.chooseColor("#123456");
        compare(tool.colors[tool.current].color, "#123456");
        const count = tool.colors.length;
        tool.chooseColor("#654321");
        compare(tool.colors.length, count);
        model.open(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        tryVerify(() => model.objectCount > 0 && model.fileName !== "");
        verify(!tool.isActive && !tool.isFree);
        compare(tool.colors[1].name, "Filament 1");
        verify(tool.current < tool.colors.length);
        const now = tool.current;
        tool.chooseColor("#123456");
        compare(tool.current, now);
        view.trigger("edit.color");
        tool.current = tool.colors.length - 1;
        model.selectAll();
        tool.keepsPainting = false;
        tool.colorSelection();
        verify(model.undoName.startsWith("Color Object"), model.undoName);
    }

    function test_picks_a_color_from_the_view() {
        const [model, view, tool] = make("box");
        tool.isSampling = true;
        mouseClick(view, 200, 150);
        verify(tool.isSampling);
        compare(tool.problem, "That has no color of its own.");
        tool.isSampling = false;
        tool.current = 4;
        mouseClick(view, 200, 150);
        tool.current = 2;
        tool.isSampling = true;
        mouseMove(view, 201, 151);
        tryCompare(tool, "sample", "Green");
        mouseClick(view, 200, 150);
        verify(!tool.isSampling && tool.isActive);
        compare(tool.current, 4);
        compare(model.undoName, "Color Object");
        model.undo();
        compare(model.undoName, "Add Box");  // Picking isn't a change.

        // One that isn't in the list.
        tool.chooseColor("#123456");
        mouseClick(view, 200, 150);
        tool.chooseColor("#654321");
        tool.isSampling = true;
        mouseClick(view, 200, 150);
        compare(tool.colors[tool.current].color, "#123456");
        // Escape ends only the picking.
        tool.isSampling = true;
        view.trigger("select.clear");
        verify(!tool.isSampling && tool.isActive);
    }

    function test_changes_the_list_of_colors() {
        const [model, , tool] = make("box");
        const count = tool.colors.length;
        tool.current = 3;
        tool.changeColor(3, "#abcdef");
        compare(tool.colors[3].name, "#ABCDEF");
        compare(tool.addColor("#010203"), count);
        compare(tool.colors.length, count + 1);
        compare(tool.addColor("#010203"), count);
        tool.removeColor(1);
        compare(tool.colors.length, count);
        compare(tool.colors[tool.current].color, "#abcdef");
        // Other documents have it too.
        const other = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        compare(other.colors[2].color, "#abcdef");
        tool.usePreset(3);
        verify(tool.colors.length < count);
        while (tool.canRemove)
            tool.removeColor(1);
        compare(tool.colors.length, 2);
        tool.removeColor(1);
        compare(tool.colors.length, 2);
        tool.usePreset(0);
        compare(tool.colors.length, count);
        compare(tool.colors[1].name, "Red");
        compare(model.undoName, "Add Box");
    }

    function test_changes_the_colors_of_filaments() {
        const [model, view, tool] = make("box");
        model.open(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        tryVerify(() => model.fileName !== "" && !tool.isFree);
        view.trigger("edit.color");
        verify(!tool.canAdd && !tool.canRemove && !tool.canRestore);
        const count = tool.colors.length;
        const before = tool.colors[1].color;
        tool.changeColor(1, "#abcdef");
        compare(tool.colors[1].color, "#abcdef");
        compare(tool.colors[1].name, "Filament 1");
        compare(model.undoName, "Change Filament Colors");
        verify(tool.isActive && tool.canRestore);
        tool.addColor("#010203");
        tool.removeColor(1);
        compare(tool.colors.length, count);
        tool.usePreset(1);
        verify(tool.colors[1].color !== "#abcdef");
        compare(tool.colors.length, count);
        tool.restoreColors();
        compare(tool.colors[1].color, before);
        verify(!tool.canRestore);
        model.undo();
        verify(tool.canRestore);
        // The user's own list is another one.
        const free = createTemporaryObject(toolComponent, testCase, {
            document: createTemporaryObject(modelComponent, testCase)
        });
        compare(free.colors[1].name, "Red");
    }

    function test_the_dialog_for_the_list() {
        const [model, , tool] = make("box");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool,
            document: model
        });
        waitForItemPolished(bar);
        mouseClick(findChild(bar, "sampleColor"));
        verify(tool.isSampling);
        compare(findChild(bar, "colorHint").text, "Click the color that you want to use.");
        mouseClick(findChild(bar, "sampleColor"));
        verify(!tool.isSampling);
        mouseClick(findChild(bar, "editColors"));
        const dialog = findChild(bar, "colorListDialog") as ColorListDialog;
        tryCompare(dialog, "opened", true);
        verify(bar.hasOpenDialog);
        const content = dialog.contentItem;
        waitForItemPolished(content);
        const count = tool.colors.length;
        mouseClick(findChild(content, "listColor2"));
        compare(dialog.chosen, 2);
        mouseClick(findChild(content, "removeColor"));
        compare(tool.colors.length, count - 1);
        compare(tool.colors[2].name, "Yellow");
        mouseClick(findChild(content, "preset0"));
        compare(tool.colors.length, count);
        verify(!findChild(content, "restoreColors").visible);
        dialog.close();
        tryCompare(dialog, "visible", false);
        bar.destroy();
        wait(0);
    }

    function test_changing_a_shape_drops_faces_that_are_gone() {
        const [model, view, tool] = make("cylinder");
        tool.target = ColorTool.Face;
        mouseClick(view, 200, 150);
        tryVerify(() => model.undoName === "Color Face");
        model.selectAll();
        model.setPrimitiveSize(2, 30);
        model.setPrimitiveSides(12);
        waitForRendering(view);
        compare(model.primitiveSides, 12);
    }

    // Drags over the view with the left button.
    function drag(view: Item, from: point, to: point, modifiers: int) {
        mousePress(view, from.x, from.y, Qt.LeftButton, modifiers);
        for (let i = 1; i <= 5; ++i)
            mouseMove(view, from.x + (to.x - from.x) * i / 5, from.y + (to.y - from.y) * i / 5, -1, Qt.LeftButton, modifiers);
        mouseRelease(view, to.x, to.y, Qt.LeftButton, modifiers);
    }

    function test_paints_with_a_brush() {
        const [model, view, tool] = make("box");
        view.trigger("edit.paint_brush");
        compare(tool.target, ColorTool.Brush);
        verify(tool.isActive && tool.isFree);
        tool.brushSize = 4;
        tool.current = 3;
        mouseMove(view, 200, 150);
        tryVerify(() => view.brushCircle.width > 0);
        const width = view.brushCircle.width;
        drag(view, Qt.point(190, 150), Qt.point(210, 150), Qt.NoModifier);
        tryCompare(model, "undoName", "Paint");
        // The colors to choose from are still those of the user.
        verify(tool.isFree && tool.colors.length > 5);
        tool.isSampling = true;
        mouseClick(view, 200, 150);
        compare(tool.current, 3);
        // The next to it has no color.
        tool.isSampling = true;
        mouseClick(view, 200, 150 + width);
        verify(tool.problem !== "");
        tool.isSampling = false;

        // The same again is no change, and one step takes all of it back.
        drag(view, Qt.point(190, 150), Qt.point(210, 150), Qt.NoModifier);
        model.undo();
        compare(model.undoName, "Add Box");
        model.redo();
        drag(view, Qt.point(180, 150), Qt.point(220, 150), Qt.ControlModifier);
        tryCompare(model, "undoName", "Remove Painting");

        // A click is enough for a spot.
        mouseClick(view, 200, 150);
        tryCompare(model, "undoName", "Paint");
        // Beside the object, a drag moves the view or selects, as usual.
        const steps = model.undoName;
        drag(view, Qt.point(5, 5), Qt.point(30, 30), Qt.NoModifier);
        compare(model.undoName, steps);
        view.trigger("mesh.brush_bigger");
        verify(tool.brushSize > 4);
        mouseMove(view, 201, 150);
        verify(view.brushCircle.width > width);
        // Escape takes back what is being painted, and then closes the tool.
        model.undo();
        mousePress(view, 200, 150);
        view.trigger("select.clear");
        mouseRelease(view, 200, 150);
        compare(model.undoName, "Remove Painting");
        verify(tool.isActive);
        view.trigger("edit.paint_brush");
        verify(!tool.isActive);
        compare(view.brushCircle.width, 0);
    }

    // The surface is still being prepared then.
    function test_strokes_right_after_inserting_are_kept() {
        const [model, view, tool] = make("box");
        tool.target = ColorTool.Brush;
        tool.brushSize = 2;
        tool.current = 3;
        mouseClick(view, 196, 150);
        mouseClick(view, 204, 150);
        tryCompare(model, "undoName", "Paint");
        tryVerify(() => {
            tool.current = 1;
            tool.isSampling = true;
            mouseClick(view, 196, 150);
            return tool.current === 3;
        });
        tryVerify(() => {
            tool.current = 1;
            tool.isSampling = true;
            mouseClick(view, 204, 150);
            return tool.current === 3;
        });
    }

    function test_painting_stays_when_a_document_is_saved() {
        const [model, view, tool] = make("box");
        view.trigger("edit.paint_brush");
        tool.current = 3;
        mouseClick(view, 200, 150);
        tryCompare(model, "undoName", "Paint");
        const file = testFiles.url("painted.3mf");
        model.saveAs(file);
        tryVerify(() => !model.hasChanges);
        const other = createTemporaryObject(modelComponent, testCase);
        other.open(file);
        tryVerify(() => other.objectCount === 1);
        view.document = other;
        tool.document = other;
        tool.isActive = true;
        tool.isSampling = true;
        tool.current = 1;
        mouseClick(view, 200, 150);
        compare(tool.current, 3);
        testFiles.remove(file);
    }

    function test_the_bar_has_the_width_of_the_brush() {
        const [model, , tool] = make("box");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool,
            document: model
        });
        testCase.Window.window.requestActivate();
        tryCompare(testCase.Window.window, "active", true);
        waitForItemPolished(bar);
        mouseClick(findChild(bar, "colorTarget3"));
        compare(tool.target, ColorTool.Brush);
        waitForItemPolished(bar);
        const field = findChild(bar, "paintBrushSize") as TextField;
        verify(field.visible && !findChild(bar, "colorAngle").visible && !findChild(bar, "colorKeeps").visible);
        field.forceActiveFocus();
        verify(bar.hasKeyboard);
        field.selectAll();
        keyClick(Qt.Key_7);
        keyClick(Qt.Key_Return);
        compare(tool.brushSize, 7);
        // The name of the key isn't the same on every system.
        const eraser = Controls.inputTexts["mesh.brush_remove"];
        verify(eraser !== "");
        verify(findChild(bar, "colorHint").text.includes(eraser), findChild(bar, "colorHint").text);
    }

    function test_the_bar() {
        const [model, , tool] = make("box");
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool,
            document: model
        });
        testCase.Window.window.requestActivate();
        tryCompare(testCase.Window.window, "active", true);
        waitForItemPolished(bar);
        mouseClick(findChild(bar, "color3"));
        compare(tool.current, 3);
        verify(findChild(bar, "color3").isCurrent && !findChild(bar, "color1").isCurrent);
        verify(findChild(bar, "colorKeeps").visible);
        mouseClick(findChild(bar, "colorKeeps"));
        verify(!tool.keepsPainting);
        mouseClick(findChild(bar, "colorTarget2"));
        compare(tool.target, ColorTool.Face);
        const angle = findChild(bar, "colorAngle") as TextField;
        verify(angle.visible && !findChild(bar, "colorKeeps").visible);
        waitForItemPolished(bar);
        verify(bar.width <= testCase.width, `${bar.width} is too wide`);
        angle.forceActiveFocus();
        verify(bar.hasKeyboard);
        angle.selectAll();
        keyClick(Qt.Key_5);
        keyClick(Qt.Key_Return);
        compare(tool.angle, 5);
        compare(findChild(bar, "colorHint").text, "Click a face.");
        const all = findChild(bar, "colorSelection");
        model.selectAll();
        verify(all.enabled);
        mouseClick(all);
        compare(model.undoName, "Color Object");
        model.clearSelection();
        verify(!all.enabled);
        mouseClick(findChild(bar, "colorClose"));
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
