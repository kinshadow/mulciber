import QtQuick
import QtTest
import App

// The section view, and measuring.
TestCase {
    id: testCase

    name: "Measure"
    when: windowShown
    width: 400
    height: 300
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: sectionComponent

        SectionView {}
    }

    Component {
        id: solidComponent

        SolidTool {}
    }

    Component {
        id: toolComponent

        MeasureTool {}
    }

    Component {
        id: viewComponent

        Viewport {
            width: 400
            height: 300
            backgroundColor: "white"
            gridColor: "white"
            objectColor: "red"
            cutterColor: "blue"
            activeHandleColor: "lime"
            // Their lines would count as edges.
            showFaults: false
        }
    }

    function near(actual: double, expected: double, tolerance = 0.01) {
        verify(Math.abs(actual - expected) <= tolerance, `${actual} is not ${expected}`);
    }

    function make(shapes: list<string>): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const section = createTemporaryObject(sectionComponent, testCase, {
            document: model
        });
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            section: section,
            measureTool: tool
        });
        for (const shape of shapes)
            view.trigger("insert." + shape);
        model.clearSelection();
        view.zoomToFit();
        return [model, view, section, tool];
    }

    // A row near the upper end of the object, where no handles are.
    function upperRow(image: var): int {
        for (let y = 0; y < 300; ++y) {
            for (let x = 100; x < 185; ++x) {
                if (image.red(x, y) - image.green(x, y) > 40 && image.blue(x, y) < 60)
                    return y + 8;
            }
        }
        fail("the object isn't in the picture");
        return 0;
    }

    // How often the brightness of the object changes along a line. Without stripes, that is only at
    // edges, which are fewer than five here.
    function stripes(view: Viewport): int {
        const image = grabImage(view);
        const y = upperRow(image);
        const isObject = x => image.red(x, y) - image.green(x, y) > 40;
        let count = 0;
        for (let x = 0; x < 399; ++x) {
            if (isObject(x) && isObject(x + 1) && Math.abs(image.red(x + 1, y) - image.red(x, y)) > 8)
                ++count;
        }
        return count;
    }

    // A box of 20 mm, or one without a lid.
    function boxFile(hasLid: bool): url {
        const corner = i => `vertex ${i & 1 ? 20 : 0} ${i & 2 ? 20 : 0} ${i & 4 ? 20 : 0}\n`;
        const sides = [[0, 2, 3, 1], [0, 1, 5, 4], [1, 3, 7, 5], [3, 2, 6, 7], [2, 0, 4, 6]];
        if (hasLid)
            sides.push([4, 5, 7, 6]);
        let text = "solid a\n";
        for (const [a, b, c, d] of sides) {
            for (const face of [[a, b, c], [a, c, d]])
                text += "facet normal 0 0 0\nouter loop\n" + face.map(corner).join("") + "endloop\nendfacet\n";
        }
        const file = testFiles.url(hasLid ? "closed.stl" : "open.stl");
        testFiles.write(file, text + "endsolid a\n");
        return file;
    }

    function test_section_fills_solids_and_not_open_meshes() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        for (const hasLid of [true, false]) {
            const [model, view, section] = make([]);
            model.open(boxFile(hasLid));
            tryCompare(model, "objectCount", 1);
            view.trigger("view.top");
            view.trigger("view.section");
            section.openTop();
            // The plane has no handles while measuring.
            view.trigger("view.measure");
            if (hasLid)
                tryVerify(() => stripes(view) > 10);
            else
                // Known a little later, since it is checked in the background.
                tryVerify(() => stripes(view) < 5);
            // Without a section there are none.
            view.trigger("view.section");
            tryVerify(() => stripes(view) < 5);
        }
    }

    function test_section_leaves_the_hole_of_a_tube_empty() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const [model, view, section] = make(["tube"]);
        view.trigger("view.front");
        view.trigger("view.section");
        // The plane has no handles while measuring.
        view.trigger("view.measure");
        const image = (verify(waitForRendering(view)), grabImage(view));
        const row = upperRow(image);
        const isObject = x => image.red(x, row) - image.green(x, row) > 40;
        let left = 0;
        while (left < 200 && !isObject(left))
            ++left;
        const width = 2 * (200 - left);
        const changes = (from, to) => {
            // Stripes get brighter and darker in turn. The wall of the hole only does one of them.
            let count = 0;
            let last = 0;
            for (let x = Math.round(left + from * width); x < left + to * width; ++x) {
                const change = image.red(x + 1, row) - image.red(x, row);
                if (Math.abs(change) > 8) {
                    count += last * change < 0 ? 1 : 0;
                    last = change;
                }
            }
            return count;
        };
        verify(changes(0.02, 0.10) >= 2);
        verify(changes(0.90, 0.98) >= 2);
        verify(changes(0.3, 0.7) <= 2, changes(0.3, 0.7));
    }

    function test_section_moves_leans_and_turns_around() {
        const [model, view, section] = make(["box"]);
        view.trigger("view.section");
        near(section.position, 128);
        near(section.minimum, 118);
        near(section.maximum, 138);
        section.position = 120;
        section.turnAround();
        near(section.position, 120);
        near(section.leanBack, 90);
        section.openTop();
        near(section.minimum, 0);
        near(section.maximum, 20);
        near(section.leanBack, 0);
        section.leanRight = 90;
        near(section.position, 128);
        // The model didn't change.
        compare(model.undoName, "Add Box");

        // Its handles are there while nothing is selected.
        section.openTop();
        const before = section.position;
        const handle = view.handlePosition(2);
        verify(handle.x > 0);
        mousePress(view, handle.x, handle.y);
        mouseMove(view, handle.x, handle.y - 15);
        mouseMove(view, handle.x, handle.y - 30);
        verify(section.position > before + 1, section.position);
        mouseRelease(view, handle.x, handle.y - 30);
        verify(section.position > before + 1);

        model.undo();
        verify(!section.isActive);
        view.trigger("view.section");
        verify(!section.isActive, "there is nothing to look into");
    }

    function test_clicks_go_through_what_is_left_out() {
        const [model, view, section] = make(["box"]);
        view.trigger("view.top");
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 1);
        model.clearSelection();
        view.trigger("view.section");
        section.openTop();
        section.position = -5;
        // Beside the handles.
        mouseClick(view, 200, 150, Qt.LeftButton);
        compare(model.selectedCount, 0);
        section.position = 50;
        mouseClick(view, 170, 130);
        compare(model.selectedCount, 1);
    }

    function test_measures_between_faces_and_corners() {
        const [model, view, section, tool] = make(["box"]);
        view.trigger("view.measure");
        verify(tool.isActive);
        view.trigger("view.top");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.things.length === 1);
        verify(tool.things[0].includes("400"), tool.things[0]);
        compare(model.selectedCount, 0);
        view.trigger("view.bottom");
        mouseClick(view, 200, 150);
        tryCompare(tool, "isWorking", false);
        compare(tool.things.length, 2);
        compare(tool.distance, "20.00 mm");
        compare(tool.values[3], "20.00 mm");
        compare(tool.values[4], "20.00 mm");
        compare(tool.values[5], "0.0°");
        verify(view.measureSpot.x > 0);

        // A third click begins again.
        view.trigger("view.front");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.things.length === 1);
        view.trigger("view.right");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.values.length > 0);
        compare(tool.values[tool.values.length - 1], "90.0°");

        // Escape forgets what was clicked, and then ends it.
        view.trigger("select.clear");
        compare(tool.things.length, 0);
        verify(tool.isActive);
        verify(view.measureSpot.x < 0);
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_kept_dimensions_follow_their_objects() {
        const [model, view, section, tool] = make(["box"]);
        const labels = view.dimensionLabels;
        const textOf = row => labels.data(labels.index(row, 0), Qt.UserRole);
        view.trigger("view.measure");
        verify(!tool.canKeep);
        view.trigger("view.top");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.things.length === 1);
        // A face alone has no length.
        verify(!tool.canKeep);
        view.trigger("view.bottom");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.canKeep);
        tool.keep();
        compare(model.undoName, "Keep Dimension");
        compare(tool.things.length, 0);
        compare(labels.rowCount(), 1);
        compare(textOf(0), "20.00 mm");

        // It is there without the tool too, unless it is switched off.
        tool.isActive = false;
        compare(labels.rowCount(), 1);
        view.trigger("view.dimensions");
        compare(labels.rowCount(), 0);
        view.trigger("view.dimensions");
        compare(labels.rowCount(), 1);

        model.selectAll();
        model.hideSelection();
        compare(labels.rowCount(), 0);
        model.undo();
        compare(labels.rowCount(), 1);

        tool.isActive = true;
        tool.removeDimension(0);
        compare(model.undoName, "Remove Dimension");
        compare(labels.rowCount(), 0);
        model.undo();
        compare(labels.rowCount(), 1);
        model.selectAll();
        model.deleteSelection();
        compare(labels.rowCount(), 0);
    }

    function test_dimensions_are_saved() {
        const [model, view, section, tool] = make(["cylinder"]);
        view.trigger("view.front");
        view.trigger("view.measure");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.canKeep);
        tool.keep();
        const labels = view.dimensionLabels;
        const text = labels.data(labels.index(0, 0), Qt.UserRole);
        compare(text, "⌀ 20.00 mm");
        const file = testFiles.url("dimension.3mf");
        model.saveAs(file);
        tryVerify(() => !model.hasChanges);
        const other = createTemporaryObject(modelComponent, testCase);
        view.document = other;
        compare(labels.rowCount(), 0);
        other.open(file);
        tryVerify(() => labels.rowCount() === 1);
        compare(labels.data(labels.index(0, 0), Qt.UserRole), text);
    }

    function test_typing_a_distance_moves_one_of_them() {
        const [model, view, section, tool] = make(["box", "box"]);
        view.trigger("view.top");
        view.trigger("view.measure");
        tool.target = 2;
        mouseClick(view, 130, 150);
        mouseClick(view, 270, 150);
        tryVerify(() => tool.names.length > 0);
        const before = tool.movableDistance;
        verify(before > 1);
        verify(tool.movingName !== "");
        tool.moveTo(3);
        compare(model.undoName, "Move to Distance");
        // It is measured again at once.
        compare(tool.things.length, 2);
        tryVerify(() => Math.abs(tool.movableDistance - 3) < 0.001);
        // The second one moved, and the other one can too.
        const second = Array.from(model.selectionPosition);
        tool.swapMoving();
        tool.moveTo(before);
        tryVerify(() => Math.abs(tool.movableDistance - before) < 0.001);
        verify(model.selectionPosition[0] < second[0] - 10);
        model.undo();
        model.undo();
        compare(model.undoName, "Add Box");
    }

    function test_faces_of_one_object_move_nothing() {
        const [model, view, section, tool] = make(["box"]);
        view.trigger("view.top");
        view.trigger("view.measure");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.things.length === 1);
        view.trigger("view.left");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.names.length > 0);
        compare(tool.movingName, "");
        tool.moveTo(3);
        compare(model.undoName, "Add Box");
    }

    function test_measures_holes() {
        const [model, view, section, tool] = make(["tube"]);
        view.trigger("view.section");
        view.trigger("view.front");
        view.trigger("view.measure");
        // The inside of the back, which is seen through the cut.
        mouseClick(view, 200, 150);
        tryVerify(() => tool.things.length === 1);
        verify(tool.things[0].startsWith("Hole"), tool.things[0]);
        verify(tool.things[0].includes("20.00 mm deep"), tool.things[0]);
    }

    function test_measures_between_whole_objects() {
        const [model, view, section, tool] = make(["box", "box"]);
        view.trigger("view.measure");
        view.trigger("view.top");
        tool.target = 2;
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const image = grabImage(view);
        const row = 150;
        const places = [];
        for (let x = 1; x < 400; ++x) {
            const is = at => image.red(at, row) - image.green(at, row) > 40;
            if (is(x) && !is(x - 1))
                places.push(x + 10);
        }
        compare(places.length, 2);
        mouseClick(view, places[0], row);
        // Again on the same one does nothing.
        mouseClick(view, places[0], row);
        compare(tool.things.length, 1);
        mouseClick(view, places[1], row);
        tryVerify(() => tool.distance !== "");
        compare(tool.values[0], tool.values[1]);
        compare(tool.values[2], "0.00 mm");
        // A change of the document would make it wrong, so it goes.
        model.selectAll();
        view.trigger("edit.delete");
        compare(tool.distance, "");
        compare(tool.things.length, 0);
    }

    function test_tells_the_size_volume_and_surface_of_the_selection() {
        const [model, view, section, tool] = make(["box"]);
        view.trigger("view.measure");
        compare(tool.selectionText, "");
        model.selectAll();
        const text = tool.selectionText;
        verify(text.includes("20.00 × 20.00 × 20.00 mm"), text);
        verify(text.includes("8.00 cm³"), text);
        verify(text.includes("24.00 cm²"), text);
        const units = UserSettings.units;
        UserSettings.units = 1 - units;
        verify(tool.selectionText.includes("0.488 in³"), tool.selectionText);
        UserSettings.units = units;
    }

    function test_measuring_and_splitting_end_each_other() {
        const [model, view, section, tool] = make(["box"]);
        const solid = createTemporaryObject(solidComponent, testCase, {
            document: model
        });
        view.solidTool = solid;
        model.selectAll();
        view.trigger("view.measure");
        view.trigger("edit.split");
        compare(solid.mode, 3);
        verify(!tool.isActive);
        view.trigger("view.measure");
        compare(solid.mode, -1);
        verify(tool.isActive);
        // Now arrows move the view and not the selection.
        view.trigger("arrange.nudge_left");
        compare(model.undoName, "Add Box");
    }
}
