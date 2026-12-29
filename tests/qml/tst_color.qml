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
