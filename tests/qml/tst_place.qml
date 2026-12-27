import QtQuick
import QtTest
import App

// Placing objects against each other.
TestCase {
    id: testCase

    name: "Place"
    when: windowShown
    width: 700
    height: 500
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: measureComponent

        MeasureTool {}
    }

    Component {
        id: toolComponent

        PlaceTool {}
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

        PlaceBar {
            y: 310
        }
    }

    function near(actual: double, expected: double, tolerance = 0.01) {
        verify(Math.abs(actual - expected) <= tolerance, `${actual} is not ${expected}`);
    }

    // Two objects beside each other, seen from above. Their middles are at 130 and 270.
    function make(shapes: list<string>): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            placeTool: tool
        });
        for (const shape of shapes)
            view.trigger("insert." + shape);
        model.clearSelection();
        view.trigger("view.top");
        return [model, view, tool];
    }

    // Where the object is that is seen there.
    function placeOf(model: DocumentModel, view: Viewport, x: double): list<double> {
        mouseClick(view, x, 150);
        compare(model.selectedCount, 1);
        const place = Array.from(model.selectionPosition);
        model.clearSelection();
        return place;
    }

    function test_puts_a_face_on_another_face() {
        const [model, view, tool] = make(["box", "box"]);
        const first = placeOf(model, view, 130);
        const second = placeOf(model, view, 270);
        verify(Math.abs(first[0] - second[0]) > 20);

        view.trigger("arrange.place_against");
        verify(tool.isActive);
        mouseClick(view, 130, 150);
        tryCompare(tool, "step", 1);
        compare(model.selectedCount, 1);
        verify(!tool.canApply);
        // On itself is impossible.
        mouseClick(view, 130, 150);
        compare(tool.step, 1);
        verify(tool.problem !== "");

        mouseClick(view, 270, 150);
        tryCompare(tool, "step", 2);
        compare(tool.problem, "");
        verify(tool.canApply);
        // So far, it is only shown.
        compare(model.undoName, "Add Box");
        near(model.selectionPosition[2], 0);
        tool.gap = 0.5;
        tool.apply();
        compare(model.undoName, "Place Against");
        near(model.selectionPosition[0], second[0]);
        near(model.selectionPosition[1], second[1]);
        near(model.selectionPosition[2], 20.5);

        // The next one can be placed, without what was typed for this one.
        verify(tool.isActive);
        compare(tool.step, 0);
        compare(tool.gap, 0);
        model.undo();
        view.trigger("arrange.place_against");
        verify(!tool.isActive);
        near(placeOf(model, view, 130)[0], first[0]);
    }

    function test_puts_holes_in_line() {
        const [model, view, tool] = make(["cylinder", "cylinder"]);
        const target = placeOf(model, view, 270);
        // From a little to the side, to see the walls.
        view.trigger("view.front");
        view.trigger("arrange.place_against");
        mouseClick(view, 130, 150);
        tryCompare(tool, "step", 1);
        verify(tool.isRound);
        mouseClick(view, 270, 150);
        tryCompare(tool, "step", 2);
        tool.gap = 30;
        tool.apply();
        compare(model.undoName, "Put in Line");
        near(model.selectionPosition[0], target[0]);
        near(model.selectionPosition[1], target[1]);
        near(Math.abs(model.selectionPosition[2]), 30);
    }

    function test_a_face_waits_for_a_face() {
        const [model, view, tool] = make(["box", "cylinder"]);
        view.trigger("view.front");
        view.trigger("arrange.place_against");
        mouseClick(view, 130, 150);
        tryCompare(tool, "step", 1);
        mouseClick(view, 270, 150);
        tryVerify(() => tool.problem !== "");
        compare(tool.step, 1);
    }

    function test_escape_goes_back_step_by_step() {
        const [model, view, tool] = make(["box", "box"]);
        view.trigger("arrange.place_against");
        mouseClick(view, 130, 150);
        mouseClick(view, 270, 150);
        tryCompare(tool, "step", 2);
        view.trigger("select.clear");
        compare(tool.step, 1);
        verify(!tool.canApply);
        view.trigger("select.clear");
        compare(tool.step, 0);
        verify(tool.isActive);
        view.trigger("select.clear");
        verify(!tool.isActive);
        compare(model.undoName, "Add Box");
    }

    function test_other_changes_and_tools_end_it() {
        const [model, view, tool] = make(["box", "box"]);
        const measure = createTemporaryObject(measureComponent, testCase, {
            document: model
        });
        view.measureTool = measure;
        view.trigger("arrange.place_against");
        mouseClick(view, 130, 150);
        tryCompare(tool, "step", 1);
        model.undo();
        compare(tool.step, 0);
        verify(tool.isActive);
        view.trigger("view.measure");
        verify(measure.isActive && !tool.isActive);
        view.trigger("arrange.place_against");
        verify(!measure.isActive && tool.isActive);
    }

    function test_shows_where_it_will_go() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const [model, view, tool] = make(["box", "box"]);
        const isObject = image => image.red(130, 200) > 40 && image.green(130, 200) < image.red(130, 200) / 2;
        view.trigger("arrange.place_against");
        view.update();
        verify(waitForRendering(view));
        verify(isObject(grabImage(view)));
        mouseClick(view, 130, 150);
        mouseClick(view, 270, 150);
        tryCompare(tool, "step", 2);
        view.update();
        verify(waitForRendering(view));
        verify(!isObject(grabImage(view)));
    }

    function test_the_bar_changes_the_result() {
        const [model, view, tool] = make(["box", "box"]);
        const target = placeOf(model, view, 270);
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        view.trigger("arrange.place_against");
        mouseClick(view, 130, 150);
        mouseClick(view, 270, 150);
        tryCompare(tool, "step", 2);
        verify(waitForPolish(testCase.Window.window));
        const shift = findChild(bar, "placeShiftX");
        shift.forceActiveFocus();
        verify(bar.hasKeyboard);
        shift.text = "";
        for (const key of "5")
            keyClick(key);
        keyClick(Qt.Key_Return);
        compare(tool.shiftX, 5);
        mouseClick(findChild(bar, "turnedOverBox"));
        verify(tool.isTurnedOver);
        mouseClick(findChild(bar, "placeApply"));
        // The tops are in one plane now.
        near(model.selectionPosition[0], target[0] + 5);
        near(model.selectionPosition[2], 0);
        compare(findChild(bar, "placeBack").text, "Close");
        mouseClick(findChild(bar, "placeBack"));
        verify(!tool.isActive);
        // Before its tool.
        bar.destroy();
        wait(0);
    }
}
