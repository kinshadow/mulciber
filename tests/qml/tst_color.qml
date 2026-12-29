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
