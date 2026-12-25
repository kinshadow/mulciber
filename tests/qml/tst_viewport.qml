import QtQuick
import QtTest
import App

TestCase {
    id: testCase

    name: "Viewport"
    when: windowShown
    width: 400
    height: 300
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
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

    // How many of the checked pixels show an object: red, and neither black nor white.
    function countObjectPixels(view: Viewport): int {
        const image = grabImage(view);
        let count = 0;
        for (let y = 0; y < view.height; y += 4) {
            for (let x = 0; x < view.width; x += 4) {
                if (image.red(x, y) > 40 && image.green(x, y) < image.red(x, y) / 2)
                    ++count;
            }
        }
        return count;
    }

    // Proves that the shaders were compiled for this platform's graphics API and really ran.
    function test_draws_a_box_and_undoes_it() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");

        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        verify(waitForRendering(view));
        compare(countObjectPixels(view), 0);

        model.addBox();
        // The handles would be in front of it.
        model.clearSelection();
        view.zoomToFit();
        verify(waitForRendering(view));
        const image = grabImage(view);
        verify(countObjectPixels(view) > 500, "the box is too small or missing");
        // In the middle of the view, and not at its edges.
        verify(image.red(200, 150) > 40 && image.green(200, 150) < 40);
        verify(Qt.colorEqual(image.pixel(2, 2), "white"));

        model.undo();
        verify(waitForRendering(view));
        compare(countObjectPixels(view), 0);
    }

    // The three visible sides must differ, or the shape can't be recognized.
    function test_sides_have_different_brightness() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");

        const model = createTemporaryObject(modelComponent, testCase);
        model.addBox();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        view.zoomToFit();
        verify(waitForRendering(view));
        const image = grabImage(view);

        const counts = new Map();
        for (let y = 0; y < 300; y += 3) {
            for (let x = 0; x < 400; x += 3) {
                if (image.green(x, y) < 10 && image.red(x, y) > 40)
                    counts.set(image.red(x, y), (counts.get(image.red(x, y)) ?? 0) + 1);
            }
        }
        const shades = Array.from(counts.values()).filter(count => count > 50);
        compare(shades.length, 3);
    }

    function test_model_names_its_undo_steps() {
        const model = createTemporaryObject(modelComponent, testCase);
        compare(model.undoName, "");
        model.addBox();
        compare(model.undoName, "Add Box");
        compare(model.objectCount, 1);
        compare(model.triangleCount, 12);
        model.undo();
        compare(model.redoName, "Add Box");
        compare(model.objectCount, 0);
        model.redo();
        compare(model.objectCount, 1);
    }

    function test_dragging_turns_the_view_and_the_wheel_zooms() {
        const model = createTemporaryObject(modelComponent, testCase);
        model.addBox();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        view.zoomToFit();
        const azimuth = view.azimuth;
        mouseDrag(view, 200, 150, 60, 0, Qt.RightButton);
        verify(view.azimuth < azimuth);

        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        verify(waitForRendering(view));
        const before = countObjectPixels(view);
        mouseWheel(view, 200, 150, 0, -360);
        verify(waitForRendering(view));
        const after = countObjectPixels(view);
        verify(after < before && after > 0, before + " became " + after);
    }

    function test_standard_views_come_from_their_actions() {
        const view = createTemporaryObject(viewComponent, testCase, {
            document: createTemporaryObject(modelComponent, testCase)
        });
        view.trigger("view.right");
        compare(view.azimuth, 90);
        view.trigger("camera.orbit_left");
        compare(view.azimuth, 105);
        verify(Controls.viewActions.includes("view.right"));
        compare(Controls.shortcuts["view.right"], ["2"]);
    }

    Component {
        id: faultsComponent

        FaultListModel {}
    }

    Component {
        id: spyComponent

        SignalSpy {}
    }

    function openFaulty(): DocumentModel {
        const model = createTemporaryObject(modelComponent, testCase);
        const spy = createTemporaryObject(spyComponent, testCase, {
            target: model,
            signalName: "meshesChecked"
        });
        // Two boxes of 20 mm. The left one is painted, and has no top.
        model.open(Qt.resolvedUrl("../data/painted_and_open.3mf"));
        tryCompare(model, "objectCount", 2);
        tryVerify(() => spy.count > 0);
        return model;
    }

    function test_clicking_selects() {
        const model = createTemporaryObject(modelComponent, testCase);
        model.addBox();
        compare(model.selectedCount, 1);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        view.zoomToFit();
        mouseClick(view, 2, 2);
        compare(model.selectedCount, 0);
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 1);
        mouseClick(view, 200, 150, Qt.LeftButton, Qt.ControlModifier);
        compare(model.selectedCount, 0);
        // Turning the view is not a click.
        mouseDrag(view, 200, 150, 40, 0);
        compare(model.selectedCount, 0);
        // Undo removes the object, and with it the selection.
        view.trigger("select.all");
        compare(model.selectedCount, 1);
        model.undo();
        compare(model.selectedCount, 0);
    }

    function test_dragging_a_box_selects_what_is_inside() {
        const model = openFaulty();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        view.trigger("view.front");
        mouseDrag(view, 5, 5, 190, 290, Qt.LeftButton, Qt.ShiftModifier);
        compare(model.selectedCount, 1);
        compare(view.selectionBox.width, 0);
        mouseDrag(view, 5, 5, 390, 290, Qt.LeftButton, Qt.ShiftModifier);
        compare(model.selectedCount, 2);
    }

    function test_lists_the_hole_of_the_selected_object() {
        const model = openFaulty();
        const faults = createTemporaryObject(faultsComponent, testCase, {
            document: model
        });
        compare(faults.count, 0);
        model.selectAll();
        compare(faults.count, 1);
        compare(faults.data(faults.index(0, 0)), "Hole 1: 28.3 mm across");
        UserSettings.units = 1;
        compare(faults.data(faults.index(0, 0)), "Hole 1: 1.11 in across");
    }

    // For each named function in `kinds`, how many pixels have a color for which it is true. Reading
    // pixels is slow, so ask for all kinds at once.
    function countAll(view, kinds) {
        const image = grabImage(view);
        const names = Object.keys(kinds);
        const found = {};
        for (const name of names)
            found[name] = 0;
        for (let y = 0; y < 300; ++y) {
            for (let x = 0; x < 400; ++x) {
                const red = image.red(x, y);
                const green = image.green(x, y);
                const blue = image.blue(x, y);
                for (const name of names) {
                    if (kinds[name](red, green, blue))
                        ++found[name];
                }
            }
        }
        return found;
    }

    function count(view, matches) {
        return countAll(view, {
            all: matches
        }).all;
    }

    function cleanup() {
        UserSettings.viewStyle = 0;
        UserSettings.orthographic = false;
        UserSettings.units = 0;
    }

    function test_draws_painting_and_shows_holes_through_the_model() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const model = openFaulty();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            objectColor: "gray",
            holeColor: "#ff00ff",
            showFaults: false
        });
        view.trigger("view.front");
        verify(waitForRendering(view));
        // The front of the left box: one triangle red, half of the other blue, and the rest the
        // color of the part, which is green.
        const {
            red,
            green,
            blue
        } = countAll(view, {
            red: (r, g, b) => r > 60 && g < 20 && b < 20,
            green: (r, g, b) => g > 60 && r < 20 && b < 20,
            blue: (r, g, b) => b > 60 && r < 20 && g < 20
        });
        verify(red > 1000, "red: " + red);
        fuzzyCompare(blue / red, 0.5, 0.05);
        // More than half, since the side is also seen a little.
        verify(green / red > 0.45, "green: " + green);

        // From below, the bottom hides the hole at the top.
        const isMagenta = (r, g, b) => r > 200 && g < 60 && b > 200;
        view.trigger("view.bottom");
        verify(waitForRendering(view));
        compare(count(view, isMagenta), 0);
        view.showFaults = true;
        verify(waitForRendering(view));
        verify(count(view, isMagenta) > 300);
    }

    function test_view_styles_show_edges_and_what_is_inside() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const model = createTemporaryObject(modelComponent, testCase);
        model.addBox();
        model.clearSelection();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            edgeColor: "#00ff00"
        });
        // From the front, the edges at the back are seen inside those at the front.
        view.trigger("view.front");
        const kinds = {
            edge: (r, g, b) => g > r + 100 && g > b + 100,
            solid: (r, g, b) => r > 40 && g < 5 && b < 5,
            pale: (r, g, b) => r > g + 30 && g > 60 && Math.abs(g - b) < 5
        };
        const look = style => {
            view.trigger("view." + style);
            verify(waitForRendering(view));
            return countAll(view, kinds);
        };
        verify(waitForRendering(view));
        const shaded = countAll(view, kinds);
        compare(shaded.edge, 0);
        verify(shaded.solid > 10000);

        const edges = look("edges");
        verify(edges.edge > 300, JSON.stringify(edges));
        verify(edges.solid > shaded.solid * 0.8, JSON.stringify(edges));
        // The edges behind are seen as well.
        const wireframe = look("wireframe");
        compare(wireframe.solid, 0);
        verify(wireframe.edge > edges.edge * 1.5, JSON.stringify([edges, wireframe]));
        const xray = look("xray");
        compare(xray.edge, 0);
        compare(xray.solid, 0);
        verify(xray.pale > shaded.solid * 0.9, JSON.stringify(xray));
        compare(look("shaded").solid, shaded.solid);
    }

    function test_an_orthographic_view_does_not_make_far_things_smaller() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const model = createTemporaryObject(modelComponent, testCase);
        model.addBox();
        model.clearSelection();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        // From the top, perspective also shows some of the sides of what isn't in the middle.
        view.trigger("view.switch_projection");
        verify(UserSettings.orthographic);
        view.trigger("view.top");
        verify(waitForRendering(view));
        const image = grabImage(view);
        const shades = new Set();
        let pixels = 0;
        for (let y = 0; y < 300; ++y) {
            for (let x = 0; x < 400; ++x) {
                if (image.green(x, y) < 5) {
                    shades.add(image.red(x, y));
                    ++pixels;
                }
            }
        }
        // Lit like any top. Only one side is seen, so there is one shade.
        compare(shades.size, 1);
        verify(Array.from(shades)[0] > 180, "shade: " + Array.from(shades));
        verify(pixels > 10000);
        // Clicking finds what is drawn.
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 1);
        mouseClick(view, 5, 5);
        compare(model.selectedCount, 0);
        mouseDrag(view, 5, 5, 390, 290, Qt.LeftButton, Qt.ShiftModifier);
        compare(model.selectedCount, 1);
    }

    function test_marks_and_lists_where_surfaces_cross() {
        const model = createTemporaryObject(modelComponent, testCase);
        const faults = createTemporaryObject(faultsComponent, testCase, {
            document: model
        });
        model.open(Qt.resolvedUrl("../data/crossing.3mf"));
        tryCompare(model, "objectCount", 1);
        model.selectAll();
        // Found after the quick checks.
        tryCompare(faults, "count", 1);
        const text = faults.data(faults.index(0, 0));
        verify(/^Pairs of faces that cross each other: \d+$/.test(text), text);

        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            objectColor: "gray",
            crossingColor: "#ff00ff"
        });
        // Half of the outline is on the back, and is seen through the model.
        view.trigger("view.isometric");
        view.zoomToFault(faults, 0);
        // The handles would be in front of it.
        model.clearSelection();
        verify(waitForRendering(view));
        const isMagenta = (r, g, b) => r > 200 && g < 60 && b > 200;
        verify(count(view, isMagenta) > 300);
        view.showFaults = false;
        verify(waitForRendering(view));
        compare(count(view, isMagenta), 0);
    }

    function near(actual, expected, tolerance) {
        verify(Math.abs(actual - expected) <= (tolerance ?? 1e-6), actual + " is not " + expected);
    }

    // Drags a handle by this much, with these keys held.
    function dragHandle(view, handle, dx, dy, held) {
        const start = view.handlePosition(handle);
        verify(start.x > 0, "the handle isn't shown");
        const keys = held ?? Qt.NoModifier;
        mousePress(view, start.x, start.y, Qt.LeftButton, keys);
        for (let i = 1; i <= 4; ++i)
            mouseMove(view, start.x + dx * i / 4, start.y + dy * i / 4, -1, Qt.LeftButton, keys);
    }

    function release(view) {
        mouseRelease(view, 5, 5);
    }

    function boxAndView() {
        const model = createTemporaryObject(modelComponent, testCase);
        model.addBox();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        view.trigger("view.front");
        // Small enough that the ends of the handles are beside it.
        for (let i = 0; i < 6; ++i)
            view.trigger("camera.zoom_out");
        return [model, view];
    }

    function test_dragging_a_handle_moves_in_steps_and_is_one_undo_step() {
        const [model, view] = boxAndView();
        const before = Array.from(model.selectionPosition);
        const azimuth = view.azimuth;
        dragHandle(view, 0, 50, 3);
        verify(/ mm$/.test(view.dragText), view.dragText);
        // Only a preview so far.
        compare(model.undoName, "Add Box");
        release(view);
        compare(view.dragText, "");
        compare(view.azimuth, azimuth);
        compare(model.undoName, "Move");
        const moved = model.selectionPosition[0] - before[0];
        verify(moved > 5, "moved " + moved);
        near(moved, Math.round(moved));
        near(model.selectionPosition[1], before[1]);
        near(model.selectionPosition[2], before[2]);
        model.undo();
        compare(Array.from(model.selectionPosition), before);
        compare(model.undoName, "Add Box");
    }

    function test_a_held_key_turns_snapping_off() {
        const [model, view] = boxAndView();
        const before = Array.from(model.selectionPosition);
        dragHandle(view, 0, 47, 0, Qt.AltModifier);
        release(view);
        const free = model.selectionPosition[0] - before[0];
        verify(free > 5, "moved " + free);
        verify(Math.abs(free - Math.round(free)) > 1e-3, "moved " + free);
    }

    function test_escape_goes_back_and_a_click_on_a_handle_moves_nothing() {
        const [model, view] = boxAndView();
        dragHandle(view, 2, 0, -40);
        verify(view.dragText !== "");
        view.trigger("select.clear");
        compare(view.dragText, "");
        mouseMove(view, 100, 100, -1, Qt.LeftButton);
        release(view);
        compare(model.undoName, "Add Box");
        compare(model.selectedCount, 1);

        const handle = view.handlePosition(0);
        mouseClick(view, handle.x, handle.y);
        compare(model.undoName, "Add Box");
    }

    function test_handles_turn_and_scale() {
        const [model, view] = boxAndView();
        view.trigger("view.top");
        for (let i = 0; i < 6; ++i)
            view.trigger("camera.zoom_out");
        view.trigger("arrange.rotate");
        compare(view.arrangeTool, 1);
        // The ring around z begins at the right. Up is counterclockwise.
        dragHandle(view, 2, 0, -80);
        compare(view.dragText, "45.0°");
        release(view);
        compare(model.undoName, "Rotate");
        near(model.selectionSize[0], 20 * Math.SQRT2, 1e-3);
        model.undo();

        view.trigger("arrange.scale");
        dragHandle(view, 0, 42, 0);
        release(view);
        compare(model.undoName, "Scale");
        const size = Array.from(model.selectionSize);
        verify(size[0] > 22, "size " + size);
        near(size[1], size[0]);
        model.undo();
        view.proportional = false;
        dragHandle(view, 0, 42, 0);
        release(view);
        near(model.selectionSize[0], size[0]);
        near(model.selectionSize[1], 20);
    }

    function test_handles_are_drawn_only_for_a_selection() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const [model, view] = boxAndView();
        view.zAxisColor = "#ff00ff";
        verify(waitForRendering(view));
        const isMagenta = (r, g, b) => r > 200 && g < 60 && b > 200;
        verify(count(view, isMagenta) > 60);
        model.clearSelection();
        verify(waitForRendering(view));
        compare(count(view, isMagenta), 0);
        compare(view.handlePosition(0), Qt.point(0, 0));
    }

    function test_nudging_follows_the_view() {
        const [model, view] = boxAndView();
        const before = Array.from(model.selectionPosition);
        view.trigger("arrange.nudge_right");
        near(model.selectionPosition[0], before[0] + 1);
        view.trigger("arrange.nudge_right_small");
        near(model.selectionPosition[0], before[0] + 1.1);
        view.trigger("arrange.nudge_up");
        near(model.selectionPosition[2], 1);
        // From the right side, right is toward the back.
        view.trigger("view.right");
        view.trigger("arrange.nudge_right");
        near(model.selectionPosition[0], before[0] + 1.1);
        near(model.selectionPosition[1], before[1] + 1);
    }

    function test_settles_mirrors_duplicates_and_deletes() {
        const [model, view] = boxAndView();
        model.moveSelectionTo(2, 30);
        near(model.selectionPosition[2], 30);
        view.trigger("arrange.settle");
        near(model.selectionPosition[2], 0);
        compare(model.undoName, "Settle");
        // Already on the plate, so there is nothing to undo.
        view.trigger("arrange.settle");
        model.undo();
        near(model.selectionPosition[2], 30);
        view.trigger("arrange.mirror_x");
        compare(model.undoName, "Mirror");
        near(model.selectionSize[0], 20);

        view.trigger("edit.duplicate");
        compare(model.objectCount, 2);
        compare(model.selectedCount, 1);
        view.trigger("edit.delete");
        compare(model.objectCount, 1);
        compare(model.selectedCount, 0);
        view.trigger("edit.delete");
        compare(model.undoName, "Delete");
    }

    function test_a_clicked_face_is_laid_on_the_plate() {
        const [model, view] = boxAndView();
        model.scaleSelection(2, 2, false);
        near(model.selectionSize[2], 40);
        const steps = model.undoName;
        view.trigger("arrange.lay_face");
        compare(view.picking, 1);
        // Its handles would be in the way.
        compare(view.handlePosition(0), Qt.point(0, 0));
        // Nothing is there, so it goes on waiting.
        mouseClick(view, 3, 3);
        compare(view.picking, 1);
        view.trigger("select.clear");
        compare(view.picking, 0);
        compare(model.selectedCount, 1);
        compare(model.undoName, steps);

        view.trigger("arrange.lay_face");
        mouseClick(view, 200, 150);
        compare(view.picking, 0);
        compare(model.undoName, "Lay Face Down");
        near(model.selectionSize[2], 20);
        near(model.selectionSize[1], 40);
        near(model.selectionPosition[2], 0);
    }

    function test_turns_around_a_clicked_point_or_each_object() {
        const [model, view] = boxAndView();
        view.trigger("arrange.rotate");
        view.trigger("view.top");
        const before = Array.from(model.selectionPosition);
        view.trigger("arrange.place_pivot");
        compare(view.picking, 2);
        compare(model.pivot, 0);
        // On the plate, to the right of the box.
        mouseClick(view, 380, 150);
        compare(view.picking, 0);
        compare(model.pivot, 2);
        model.rotateSelection(2, 180);
        verify(model.selectionPosition[0] > before[0] + 20, "at " + Array.from(model.selectionPosition));
        near(model.selectionPosition[1], before[1], 1);
        model.undo();

        view.trigger("edit.duplicate");
        view.trigger("select.all");
        model.pivot = 1;
        const size = Array.from(model.selectionSize);
        model.rotateSelection(2, 90);
        // Each turned in its place.
        near(model.selectionSize[0], size[0]);
        near(model.selectionSize[1], size[1]);
        model.pivot = 0;
        model.rotateSelection(2, 90);
        near(model.selectionSize[0], size[1]);
    }

    function test_works_along_the_axes_of_a_turned_object() {
        const [model, view] = boxAndView();
        model.rotateSelection(2, 45);
        near(model.selectionSize[0], 20 * Math.SQRT2);
        view.trigger("arrange.switch_axes");
        verify(model.usesObjectAxes);
        near(model.selectionSize[0], 20);
        model.scaleSelection(0, 1.5, false);
        near(model.selectionSize[0], 30);
        near(model.selectionSize[1], 20);
        const before = Array.from(model.selectionPosition);
        dragHandle(view, 0, 50, 0);
        release(view);
        const right = model.selectionPosition[0] - before[0];
        verify(right > 3, "moved " + right);
        near(model.selectionPosition[1] - before[1], right);
        view.trigger("arrange.switch_axes");
        verify(!model.usesObjectAxes);
    }

    function test_cuts_copies_and_pastes() {
        const [model, view] = boxAndView();
        const place = Array.from(model.selectionPosition);
        verify(!model.canPaste);
        view.trigger("edit.paste");
        compare(model.objectCount, 1);
        view.trigger("edit.cut");
        compare(model.objectCount, 0);
        compare(model.undoName, "Cut");
        verify(model.canPaste);
        view.trigger("edit.paste");
        compare(model.undoName, "Paste");
        compare(model.selectedCount, 1);
        compare(Array.from(model.selectionPosition), place);
        view.trigger("edit.copy");
        view.trigger("edit.paste");
        compare(model.objectCount, 2);
        near(model.selectionPosition[0], place[0] + 25);
        // Also into a new document, which can then be saved.
        model.clear();
        view.trigger("edit.paste");
        compare(model.objectCount, 1);
        verify(model.canSave);
    }

    // Saving would lose the painting.
    function test_painted_objects_can_be_pasted_but_not_saved_yet() {
        const model = openFaulty();
        model.selectAll();
        model.copySelection();
        model.clear();
        model.paste();
        compare(model.objectCount, 2);
        verify(!model.canSave);
        model.undo();
        model.addBox();
        verify(model.canSave);
    }
}
