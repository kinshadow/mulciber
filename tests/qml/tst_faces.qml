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
        // The most blue of a place beside the handles, and how much of it is mostly the red surface.
        const look = () => {
            const image = grabImage(view);
            let [blue, surface] = [0, 0];
            for (let x = 130; x < 145; ++x) {
                for (let y = 130; y < 145; ++y) {
                    blue = Math.max(blue, image.blue(x, y));
                    surface += image.red(x, y) > 2 * image.blue(x, y) ? 1 / 225 : 0;
                }
            }
            return [blue, surface];
        };
        const isMarked = () => look()[0] > 20;
        tryVerify(isMarked);
        // The surface is seen through it, so that its details aren't lost and it doesn't look painted.
        verify(look()[1] > 0.8, look());
        // Around it is a line that can't be overlooked, with a rim.
        const image = grabImage(view);
        const line = Array.from(Array(200).keys()).filter(x => image.blue(x, 150) > 200 && image.red(x, 150) < 60);
        verify(line.length > 1 && line.length < 6, line);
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
