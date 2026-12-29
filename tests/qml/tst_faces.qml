import QtQuick
import QtTest
import App

// Selecting faces.
TestCase {
    id: testCase

    name: "Faces"
    when: windowShown
    width: 400
    height: 500
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: toolComponent

        FaceSelectTool {}
    }

    Component {
        id: colorComponent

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
            selectionColor: "blue"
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
            faceSelectTool: tool
        });
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("select.faces");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_selects_a_triangle_a_flat_or_a_smooth_region() {
        const [model, view, tool] = make("sphere");
        tool.kind = FaceSelectTool.OneTriangle;
        mouseClick(view, 200, 145);
        compare(tool.count, 1);
        tool.kind = FaceSelectTool.Smooth;
        mouseClick(view, 200, 145);
        tryCompare(tool, "count", model.triangleCount);
        tool.angle = 0;
        mouseClick(view, 200, 145);
        verify(tool.count < 10, tool.count);
        // Beside the object, a click takes all of it away.
        mouseClick(view, 5, 5);
        compare(tool.count, 0);
    }

    function test_adds_and_takes_away() {
        const [model, view, tool] = make("box");
        mouseClick(view, 200, 150);
        tryCompare(tool, "count", 2);
        const area = tool.area;
        view.trigger("view.front");
        mouseClick(view, 200, 150, Qt.LeftButton, Qt.ControlModifier);
        compare(tool.count, 4);
        verify(tool.area !== area);
        mouseClick(view, 5, 5, Qt.LeftButton, Qt.ControlModifier);
        compare(tool.count, 4);
        mouseClick(view, 200, 150, Qt.LeftButton, Qt.ControlModifier);
        compare(tool.count, 2);
        mouseClick(view, 200, 150);
        compare(tool.count, 2);
        // Moving keeps it, and another surface doesn't.
        model.moveSelectionTo(0, 50);
        compare(tool.count, 2);
        model.setPrimitiveSize(0, 35);
        compare(tool.count, 0);
    }

    function test_the_selection_is_seen_only_from_its_side() {
        const [model, view, tool] = make("box");
        mouseClick(view, 200, 150);
        tryCompare(tool, "count", 2);
        // The parts of a place beside the handles that are blue, white, and as without the selection.
        const look = () => {
            const image = grabImage(view);
            let [dots, rims, plain] = [0, 0, 0];
            for (let x = 130; x < 145; ++x) {
                for (let y = 130; y < 145; ++y) {
                    const isBlue = image.blue(x, y) > 200;
                    if (isBlue && image.red(x, y) > 200)
                        ++rims;
                    else if (isBlue)
                        ++dots;
                    else if (image.blue(x, y) < 20 && image.red(x, y) > 40)
                        ++plain;
                }
            }
            return [dots / 225, rims / 225, plain / 225];
        };
        const isMarked = () => look()[0] > 0;
        tryVerify(isMarked);
        // The surface can be seen between the dots, so that it doesn't look painted.
        const [dots, rims, plain] = look();
        verify(dots > 0.03 && rims > 0.03 && plain > 0.4, [dots, rims, plain]);
        view.trigger("view.bottom");
        waitForRendering(view);
        verify(!isMarked());
        tool.isActive = false;
        view.trigger("view.top");
        waitForRendering(view);
        verify(!isMarked());
    }

    function test_colors_what_is_selected() {
        const [model, view, tool] = make("box");
        const colors = createTemporaryObject(colorComponent, testCase, {
            document: model
        });
        tool.color(colors, 3);
        compare(model.undoName, "Add Box");
        mouseClick(view, 200, 150);
        tryCompare(tool, "count", 2);
        tool.color(colors, 3);
        compare(model.undoName, "Color Faces");
        compare(tool.count, 2);
        model.undo();
        compare(tool.count, 2);
        view.trigger("insert.box");
        model.selectAll();
        model.lockSelection();
        tool.color(colors, 3);
        verify(tool.problem.includes("locked"), tool.problem);
        verify(model.undoName !== "Color Faces");
    }
}
