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
        // One of the handles is red as well.
        model.clearSelection();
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

    function test_two_fingers_orbit_and_pan_if_scrolling_means_a_trackpad() {
        const [model, view] = boxAndView();
        const azimuth = view.azimuth;
        // Not over the object, since pointing at something else would change what it turns around.
        mouseWheel(view, 200, 150, 120, 0);
        compare(view.azimuth, azimuth);
        UserSettings.scrollMeans = 2;
        mouseWheel(view, 200, 150, 60, 0);
        verify(view.azimuth !== azimuth);
        view.trigger("view.front");
        const start = view.handlePosition(0);
        mouseWheel(view, 200, 150, 60, 0, Qt.NoButton, Qt.ShiftModifier);
        const moved = view.handlePosition(0);
        compare(view.azimuth, 0);
        // Along with the fingers. What is deeper than the pointed-at place moves less.
        near(moved.x - start.x, 45, 10);

        // How Windows reports pinching.
        for (const means of [1, 2]) {
            UserSettings.scrollMeans = means;
            view.trigger("view.front");
            const before = view.handlePosition(0).x;
            for (let i = 0; i < 10; ++i)
                mouseWheel(view, 5, 5, 0, -30, Qt.NoButton, Qt.ControlModifier);
            compare(view.azimuth, 0);
            // Everything comes closer to the pointer.
            verify(view.handlePosition(0).x < before - 10, "it didn't zoom");
        }
        UserSettings.scrollMeans = 0;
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
        UserSettings.designMode = false;
        UserSettings.snapsToGrid = false;
        UserSettings.snapsToObjects = true;
        UserSettings.groundStep = 0;
        UserSettings.viewStyle = 0;
        UserSettings.smoothShading = false;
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

    // The largest step in brightness between neighbors, along a line across the middle.
    function largestStep(view) {
        const image = grabImage(view);
        let largest = 0;
        for (let x = 160; x < 240; ++x)
            largest = Math.max(largest, Math.abs(image.red(x + 1, 150) - image.red(x, 150)));
        return largest;
    }

    function test_smooth_shading_hides_triangles_but_not_sharp_edges() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        view.trigger("insert.cylinder");
        model.setPrimitiveSides(16);
        model.clearSelection();
        view.trigger("view.front");
        view.trigger("view.zoom_to_fit");
        verify(waitForRendering(view));
        const flat = largestStep(view);
        verify(flat > 10, flat);
        view.trigger("view.smooth_shading");
        verify(UserSettings.smoothShading);
        tryVerify(() => largestStep(view) < flat / 3);
        view.trigger("view.smooth_shading");
        tryVerify(() => largestStep(view) === flat);

        // The sides of a box are the same either way.
        model.selectAll();
        view.trigger("edit.delete");
        view.trigger("insert.box");
        model.clearSelection();
        view.trigger("view.isometric");
        verify(waitForRendering(view));
        const box = largestStep(view);
        verify(box > 10, box);
        view.trigger("view.smooth_shading");
        verify(waitForRendering(view));
        fuzzyCompare(largestStep(view), box, 2);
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

    function test_aligns_with_what_was_selected_first() {
        const [model, view] = boxAndView();
        view.trigger("insert.cylinder");
        view.trigger("insert.sphere");
        // Off the plate, and the sphere is selected already.
        model.moveSelectionTo(2, 30);
        const place = Array.from(model.selectionPosition);
        view.trigger("arrange.align_left");
        compare(model.undoName, "Move");
        view.trigger("select.all");
        view.trigger("arrange.align_bottom");
        compare(model.undoName, "Align");
        near(model.selectionPosition[2], 30);
        near(model.selectionSize[2], 20);
        view.trigger("arrange.align_middle_x");
        view.trigger("arrange.align_middle_y");
        near(model.selectionPosition[0], place[0]);
        near(model.selectionPosition[1], place[1]);
        near(model.selectionSize[0], 20);
        // They are there already, so this isn't another undo step.
        view.trigger("arrange.align_middle_y");
        view.trigger("arrange.equal_gaps_x");
        compare(model.undoName, "Align");
        for (let i = 0; i < 3; ++i)
            model.undo();
        compare(model.undoName, "Move");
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
        testFiles.emptyClipboard();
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

    function test_groups_ungroups_and_separates() {
        const [model, view] = boxAndView();
        view.trigger("edit.duplicate");
        model.selectAll();
        verify(!model.canUngroup);
        view.trigger("edit.group");
        compare(model.objectCount, 1);
        compare(model.undoName, "Group");
        verify(model.canUngroup);
        // Its pieces are its parts.
        view.trigger("edit.separate");
        tryCompare(model, "objectCount", 2);
        compare(model.undoName, "Separate Pieces");
        model.undo();
        model.selectAll();
        view.trigger("edit.ungroup");
        compare(model.objectCount, 2);
        compare(model.selectedCount, 2);

        const spy = createTemporaryObject(spyComponent, testCase, {
            target: model,
            signalName: "notSeparated"
        });
        view.trigger("edit.separate");
        tryCompare(spy, "count", 1);
        compare(model.objectCount, 2);
    }

    function test_hidden_and_locked_objects_can_not_be_selected() {
        const [model, view] = boxAndView();
        view.zoomToFit();
        view.trigger("edit.lock");
        verify(model.hasLocked);
        compare(model.selectedCount, 0);
        model.selectAll();
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 0);
        view.trigger("edit.unlock_all");
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 1);

        view.trigger("view.hide");
        verify(model.hasHidden);
        compare(model.selectedCount, 0);
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 0);
        if (GraphicsInfo.api !== GraphicsInfo.Software) {
            verify(waitForRendering(view));
            compare(countObjectPixels(view), 0);
        }
        model.undo();
        verify(!model.hasHidden);
        model.redo();
        view.trigger("view.show_all");
        verify(!model.hasHidden);
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 1);
    }

    function test_inverting_selects_what_was_not_selected() {
        const [model, view] = boxAndView();
        view.trigger("edit.duplicate");
        view.trigger("edit.duplicate");
        const step = model.undoName;
        compare(model.selectedCount, 1);
        view.trigger("select.invert");
        compare(model.selectedCount, 2);
        view.trigger("select.invert");
        compare(model.selectedCount, 1);
        compare(model.undoName, step);

        // What is locked stays out.
        view.trigger("select.invert");
        view.trigger("edit.lock");
        compare(model.selectedCount, 0);
        view.trigger("select.invert");
        compare(model.selectedCount, 1);
        view.trigger("select.invert");
        compare(model.selectedCount, 0);
    }

    function test_isolating_changes_nothing_and_shows_the_same_as_before() {
        const [model, view] = boxAndView();
        view.trigger("edit.duplicate");
        view.trigger("edit.duplicate");
        view.trigger("view.hide");
        const step = model.undoName;
        model.selectAll();
        compare(model.selectedCount, 2);
        model.clearSelection();
        view.trigger("view.isolate");
        verify(!model.isIsolated);
        view.zoomToFit();
        view.trigger("insert.box");
        view.trigger("view.isolate");
        verify(model.isIsolated);
        model.selectAll();
        compare(model.selectedCount, 1);
        compare(model.undoName, "Add Box");
        view.trigger("view.isolate");
        verify(!model.isIsolated);
        verify(model.hasHidden);
        model.selectAll();
        compare(model.selectedCount, 3);
        // It ends when nothing is left of what it shows.
        model.undo();
        compare(model.undoName, step);
        model.redo();
        model.clearSelection();
        view.trigger("insert.box");
        view.trigger("view.isolate");
        view.trigger("edit.delete");
        verify(!model.isIsolated);
    }

    function test_inserts_every_shape_and_changes_it_later() {
        const [model, view] = boxAndView();
        const names = ["box", "cylinder", "cone", "pyramid", "sphere", "wedge", "hexagonal_prism", "tetrahedron", "torus", "tube"];
        for (const [i, name] of names.entries()) {
            view.trigger("insert." + name);
            compare(model.objectCount, i + 2);
            compare(model.selectedCount, 1);
            compare(model.primitiveShape, i);
            near(model.selectionPosition[2], 0);
        }
        model.clearSelection();
        compare(model.primitiveShape, -1);
    }

    function test_new_shapes_appear_where_the_user_looks() {
        const [model, view] = boxAndView();
        view.trigger("view.top");
        view.trigger("view.zoom_to_fit");
        const box = Array.from(model.selectionPosition);
        view.trigger("insert.cone");
        near(model.selectionPosition[0], box[0] + 25, 0.1);
        near(model.selectionPosition[1], box[1], 0.1);
    }

    function test_a_scaled_primitive_shows_and_takes_its_real_size() {
        const [model, view] = boxAndView();
        model.scaleSelection(0, 2, false);
        near(model.primitiveSize[0], 40);
        near(model.primitiveSize[1], 20);
        model.setPrimitiveSize(0, 60);
        near(model.selectionSize[0], 60);
        near(model.primitiveSize[0], 60);
        // Turned, it still has the same width.
        model.rotateSelection(2, 90);
        near(model.primitiveSize[0], 60);
        near(model.selectionSize[1], 60);
        // Grows up from the plate.
        model.setPrimitiveSize(2, 50);
        near(model.selectionPosition[2], 0);
        near(model.selectionSize[2], 50);
        // Nonsense is replaced or ignored.
        const step = model.undoName;
        model.setPrimitiveSize(2, NaN);
        near(model.selectionSize[2], 50);
        model.setPrimitiveSize(2, -5);
        near(model.selectionSize[2], 0.1);
        model.undo();
        compare(model.undoName, step);
        near(model.selectionSize[2], 50);
    }

    function test_duplicates_of_a_primitive_change_on_their_own() {
        const [model, view] = boxAndView();
        view.trigger("edit.duplicate");
        compare(model.primitiveShape, 0);
        model.setPrimitiveSize(1, 30);
        near(model.selectionSize[1], 30);
        view.trigger("select.all");
        compare(model.primitiveShape, -1);
        model.setPrimitiveSize(1, 50);
        compare(model.undoName, "Change Box");
        near(model.selectionSize[1], 30);
    }

    Component {
        id: toolComponent

        SolidTool {}
    }

    // Two boxes of 20 mm that share half of their volume. The right one was selected first.
    function overlappingBoxes() {
        const [model, view] = boxAndView();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        const middle = model.selectionPosition[0];
        view.trigger("edit.duplicate");
        model.moveSelectionTo(0, middle + 10);
        const step = model.undoName;
        view.trigger("select.all");
        near(model.selectionSize[0], 30);
        return [model, view, tool, step];
    }

    function test_combining_shows_a_result_before_it_is_applied() {
        const [model, view, tool, step] = overlappingBoxes();
        for (const [action, name, width] of [["edit.merge", "Merge", 30], ["edit.subtract", "Subtract", 10], ["edit.intersect", "Intersect", 10]]) {
            view.trigger("select.all");
            view.trigger(action);
            compare(tool.otherNames.length, 1);
            tryVerify(() => tool.canApply);
            compare(tool.problem, "");
            // Nothing has changed yet.
            compare(model.objectCount, 2);
            compare(model.undoName, step);
            tool.apply();
            compare(tool.mode, -1);
            compare(model.objectCount, 1);
            compare(model.undoName, name);
            near(model.selectionSize[0], width);
            model.undo();
            compare(model.objectCount, 2);
        }
    }

    function test_subtracting_from_all_names_what_it_cuts() {
        const [model, view] = boxAndView();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        const middle = model.selectionPosition[0];
        // One that overlaps the first by half, and is the cutter.
        view.trigger("edit.duplicate");
        model.moveSelectionTo(0, middle + 10);
        const step = model.undoName;
        view.trigger("edit.subtract_from_all");
        compare(tool.mode, 6);
        compare(tool.otherNames.length, 1);
        tryVerify(() => tool.canApply);
        verify(tool.hint.startsWith("Objects that will be cut: Box"), tool.hint);
        compare(model.undoName, step);
        tool.keepsOthers = true;
        verify(!tool.canApply);
        tryVerify(() => tool.canApply);
        tool.apply();
        tool.keepsOthers = false;
        compare(tool.mode, -1);
        compare(model.undoName, "Subtract from All");
        compare(model.objectCount, 2);
        compare(model.selectedCount, 1);
        near(model.selectionSize[0], 10);
        // Now they only touch, so nothing is left to do.
        view.trigger("edit.subtract_from_all");
        tryVerify(() => tool.hint.includes("overlaps no other object"));
        verify(!tool.canApply);
        view.trigger("select.clear");
        compare(tool.mode, -1);
        model.undo();
        compare(model.undoName, step);
        // A locked one is left alone, and named.
        view.trigger("select.all");
        model.lockSelection();
        view.trigger("insert.box");
        model.moveSelectionTo(0, middle);
        model.moveSelectionTo(1, 128 - 10);
        view.trigger("edit.subtract_from_all");
        tryVerify(() => tool.hint.includes("Hidden or locked"));
        verify(!tool.canApply);
    }

    // A box of 20 mm with a hole through it, which is selected.
    function boxWithHole() {
        const [model, view] = boxAndView();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        verify(model.canInsertHole && !model.hasHoles);
        view.trigger("insert.hole_cylinder");
        return [model, view, tool];
    }

    function test_a_hole_is_moved_and_changed_until_it_is_cut() {
        const [model, view, tool] = boxWithHole();
        compare(model.undoName, "Add Cylinder as Hole");
        compare(model.objectCount, 1);
        compare(model.selectedCount, 1);
        compare(model.selectedPartRole, 1);
        // As high as the box, and a millimeter more on both sides.
        near(model.selectionSize[0], 10);
        near(model.selectionSize[2], 22);
        near(model.selectionPosition[2], -1);

        const left = model.selectionPosition[0];
        view.trigger("arrange.nudge_right");
        near(model.selectionPosition[0], left + 1);
        const from = view.handlePosition(1);
        mousePress(view, from.x, from.y);
        mouseMove(view, from.x + 20, from.y);
        verify(view.dragText !== "");
        mouseRelease(view, from.x + 20, from.y);
        compare(model.undoName, "Move");
        verify(model.selectionPosition[0] > left + 1);
        model.moveSelectionTo(0, left);
        model.setPrimitiveSize(0, 6);
        near(model.selectionSize[0], 6);
        model.rotateSelection(2, 45);
        model.scaleSelection(0, 2, true);
        compare(model.primitiveShape, 1);
        near(model.primitiveSize[0], 12);

        // The box stayed where it was.
        model.clearSelection();
        compare(model.selectedPartRole, -1);
        model.selectAll();
        near(model.selectionSize[0], 20);
        near(model.selectionPosition[0], left);

        verify(model.hasHoles);
        const triangles = model.triangleCount;
        view.trigger("edit.cut_holes");
        tryVerify(() => tool.canApply);
        compare(model.triangleCount, triangles);
        tool.apply();
        compare(model.undoName, "Cut Holes");
        verify(!model.hasHoles);
        compare(model.objectCount, 1);
        near(model.selectionSize[0], 20);
        verify(model.triangleCount > 12);
        // Nothing left to cut.
        view.trigger("edit.cut_holes");
        compare(tool.mode, -1);
    }

    function test_joins_boxes_that_lie_against_each_other() {
        const [model, view, tool] = boxWithHole();
        model.selectAll();
        view.trigger("edit.delete");
        view.trigger("insert.box");
        const left = model.selectionPosition[0];
        view.trigger("insert.box");
        model.moveSelectionTo(0, left + 21);
        model.selectAll();
        const triangles = model.triangleCount;
        view.trigger("edit.join");
        compare(tool.mode, 5);
        tryVerify(() => !tool.isWorking);
        // They are 1 mm apart.
        verify(!tool.canApply);
        verify(tool.problem.includes("larger gap"), tool.problem);
        verify(!tool.joinsOpenings);
        tool.largestGap = 1.5;
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        verify(tool.note.includes("1"), tool.note);
        compare(model.triangleCount, triangles);
        verify(!tool.canLineUpHoles);
        tool.apply();
        compare(model.undoName, "Join Touching");
        compare(model.objectCount, 1);
        near(model.selectionSize[0], 41);
        model.undo();
        compare(model.objectCount, 2);
    }

    function test_holes_are_lined_up_when_joining() {
        const [model, view, tool] = boxWithHole();
        view.trigger("edit.cut_holes");
        tryVerify(() => tool.canApply);
        tool.apply();
        model.selectAll();
        const [x, y, z] = model.selectionPosition;
        view.trigger("edit.duplicate");
        compare(model.objectCount, 2);
        // On top of the other one, but not quite.
        model.moveSelectionTo(0, x + 0.6);
        model.moveSelectionTo(1, y);
        model.moveSelectionTo(2, z + 20.2);
        model.selectAll();
        near(model.selectionSize[0], 20.6);
        view.trigger("edit.join");
        tryVerify(() => tool.canApply);
        verify(!tool.joinsOpenings);
        verify(tool.canLineUpHoles);
        verify(tool.note.includes("0.60"), tool.note);
        tool.linesUpHoles = true;
        tryVerify(() => tool.canApply);
        verify(tool.canLineUpHoles);
        verify(!tool.note.includes("0.60"), tool.note);
        tool.apply();
        compare(model.objectCount, 1);
        near(model.selectionSize[0], 20, 0.001);
        near(model.selectionSize[2], 40.2, 0.001);
    }

    function test_a_selected_hole_is_copied_and_deleted_by_itself() {
        const [model, view, tool] = boxWithHole();
        const left = model.selectionPosition[0];
        const triangles = model.triangleCount;
        view.trigger("edit.duplicate");
        compare(model.selectedPartRole, 1);
        near(model.selectionPosition[0], left + 10);
        view.trigger("edit.delete");
        compare(model.triangleCount, triangles);
        compare(model.objectCount, 1);
        // Now the whole object is selected.
        compare(model.selectedCount, 1);
        compare(model.selectedPartRole, -1);
        model.undo();
        compare(model.selectedPartRole, -1);
        model.undo();

        view.trigger("select.clear");
        view.trigger("select.all");
        view.trigger("insert.hole_sphere");
        view.trigger("edit.cut");
        compare(model.undoName, "Cut");
        compare(model.triangleCount, triangles);
        view.trigger("edit.paste");
        compare(model.selectedPartRole, 1);
        compare(model.primitiveShape, 4);
        // Only this one is cut.
        view.trigger("edit.cut_holes");
        tryVerify(() => tool.canApply);
        tool.apply();
        verify(model.hasHoles);
        // Without an object to be in, it is one itself.
        model.clearSelection();
        verify(!model.canInsertHole);
        view.trigger("insert.hole_box");
        compare(model.undoName, "Cut Holes");
        view.trigger("edit.paste");
        compare(model.objectCount, 2);
        compare(model.selectedPartRole, -1);
        compare(model.primitiveShape, 4);
    }

    function test_a_second_click_selects_the_hole() {
        const [model, view] = boxWithHole();
        view.trigger("view.top");
        view.trigger("select.clear");
        // The hole sticks out of the top, in the middle.
        mouseClick(view, 200, 150);
        compare(model.selectedCount, 1);
        compare(model.selectedPartRole, -1);
        mouseClick(view, 200, 150);
        compare(model.selectedPartRole, 1);
        // Beside it is the box.
        const box = view.handlePosition(1);
        mouseClick(view, 200 + 1.5 * (box.x - 200), 150);
        view.trigger("select.clear");
        compare(model.selectedCount, 0);
    }

    function test_a_hole_can_not_change_a_locked_copy() {
        const [model, view] = boxWithHole();
        view.trigger("edit.lock");
        compare(model.selectedCount, 0);
        verify(!model.canInsertHole);
    }

    function test_subtracting_can_leave_a_hole_that_can_be_moved() {
        const [model, view, tool] = overlappingBoxes();
        view.trigger("edit.subtract");
        tool.makesHoles = true;
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.objectCount, 1);
        verify(model.hasHoles);
        near(model.selectionSize[0], 20);
        view.trigger("edit.cut_holes");
        tryVerify(() => tool.canApply);
        tool.apply();
        near(model.selectionSize[0], 10);
    }

    function test_draws_holes_see_through_in_their_own_color() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const [model, view] = boxWithHole();
        view.negativeColor = "#00c000";
        view.trigger("view.top");
        view.trigger("select.clear");
        verify(waitForRendering(view));
        const image = grabImage(view);
        verify(image.green(200, 150) > image.green(120, 150) || image.green(200, 150) > 60);
        verify(image.red(200, 150) > 20, "the box can't be seen through it");
    }

    function test_escape_ends_combining_and_changes_nothing() {
        const [model, view, tool, step] = overlappingBoxes();
        view.trigger("edit.merge");
        verify(tool.isWorking);
        view.trigger("select.clear");
        compare(tool.mode, -1);
        verify(!tool.isWorking && !tool.canApply);
        tool.apply();
        compare(model.undoName, step);
        // The next one deselects.
        compare(model.selectedCount, 2);
        view.trigger("select.clear");
        compare(model.selectedCount, 0);
        view.trigger("edit.merge");
        compare(tool.mode, -1);
        // Its choices can be set while it is idle.
        tool.keepsOthers = true;
        verify(!tool.isWorking);
    }

    function test_swapping_cuts_the_other_object() {
        const [model, view, tool] = overlappingBoxes();
        const middle = model.selectionPosition[0];
        view.trigger("edit.subtract");
        tool.apply();
        verify(model.objectCount === 2, "applied before there was a result");
        tool.swap();
        tryVerify(() => tool.canApply);
        tool.apply();
        near(model.selectionPosition[0], middle - 10);
        model.undo();
        view.trigger("select.all");
        view.trigger("edit.subtract");
        tool.keepsOthers = true;
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.objectCount, 2);
    }

    function test_a_cut_keeps_the_painting_and_colors_its_inside() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const model = openFaulty();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        verify(!tool.choosesPainting);
        // The gray solid on the right.
        model.clearSelection();
        view.trigger("view.zoom_to_fit");
        view.trigger("view.top");
        verify(waitForRendering(view));
        mouseClick(view, 280, 150);
        compare(model.selectedCount, 1);
        view.trigger("edit.split");
        verify(tool.choosesPainting && tool.keepsPainting);
        compare(tool.surfaceChoices.map(choice => choice.name), ["As the object", "Filament 1", "Filament 2", "Filament 3", "Filament 4"]);
        compare(tool.surfaceChoice, 0);
        tool.surfaceChoice = 2;
        compare(tool.surfaceChoice, 2);
        tool.keptSide = 2;
        tryVerify(() => tool.canApply);
        tool.apply();
        view.trigger("view.top");
        view.trigger("view.zoom_to_selection");
        model.clearSelection();
        verify(waitForRendering(view));
        const image = grabImage(view);
        verify(image.red(200, 150) > 150 && image.green(200, 150) < 60, "the cut is red");

        // It is remembered, but only used if painting is kept.
        model.undo();
        model.clearSelection();
        view.trigger("view.zoom_to_fit");
        view.trigger("view.top");
        verify(waitForRendering(view));
        mouseClick(view, 280, 150);
        compare(model.selectedCount, 1);
        view.trigger("edit.split");
        compare(tool.surfaceChoice, 2);
        tool.keepsPainting = false;
        verify(tool.choosesPainting);
        tryVerify(() => tool.canApply);
        tool.apply();
        model.clearSelection();
        verify(waitForRendering(view));
        const gray = grabImage(view);
        view.trigger("select.all");
        view.trigger("edit.split");
        tool.surfaceChoice = 0;
        tool.keepsPainting = true;
        verify(Math.abs(gray.red(200, 150) - gray.green(200, 150)) < 10, "the cut is gray");
    }

    function test_shows_each_kind_of_painting() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            unpaintedColor: "#808080",
            paintedHereColor: "#0000ff",
            paintedNotHereColor: "#ff0000"
        });
        compare(view.paintLayers, [0]);
        view.trigger("view.next_painting");
        compare(view.paintLayer, 0);
        model.open(Qt.resolvedUrl("../data/supported.3mf"));
        tryCompare(model, "objectCount", 1);
        compare(view.paintLayers, [0, 1]);
        view.trigger("view.top");
        view.trigger("view.zoom_to_fit");
        const spots = () => {
            verify(waitForRendering(view));
            const image = grabImage(view);
            // On both halves of the top, beside the line between them.
            return [[210, 160], [190, 140]].map(([x, y]) => [image.red(x, y), image.green(x, y), image.blue(x, y)]);
        };
        for (const [red, green, blue] of spots())
            verify(red > 150 && green > 150 && blue < 80, [red, green, blue]);
        view.trigger("view.next_painting");
        compare(view.paintLayer, 1);
        const [front, back] = spots();
        verify(front[2] > 150 && front[0] < 80, front);
        verify(back[0] > 150 && back[2] < 80, back);
        // This document has none of that kind.
        view.paintLayer = 3;
        compare(view.paintLayer, 1);
        model.clear();
        compare(view.paintLayer, 0);
        compare(view.paintLayers, [0]);
    }

    function test_merging_asks_about_colors_only_if_they_differ() {
        const [model, view, tool] = overlappingBoxes();
        view.trigger("edit.merge");
        verify(!tool.choosesPainting);
        compare(tool.surfaceChoices.length, 0);
        view.trigger("edit.subtract");
        compare(tool.surfaceChoices.length, 2);
        tool.makesHoles = true;
        verify(!tool.choosesPainting);
        tool.makesHoles = false;
    }

    function test_combining_ends_when_the_document_changes() {
        const [model, view, tool] = overlappingBoxes();
        view.trigger("edit.merge");
        model.undo();
        compare(tool.mode, -1);
        view.trigger("select.all");
        view.trigger("edit.merge");
        model.clearSelection();
        compare(tool.mode, -1);
    }

    function test_objects_that_are_not_solid_are_named() {
        const model = openFaulty();
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        model.selectAll();
        view.trigger("edit.merge");
        verify(tool.choosesPainting);
        tryVerify(() => tool.problem !== "");
        verify(!tool.canApply);
        verify(tool.problem.includes(tool.baseName), tool.problem);
    }

    function test_splits_at_the_height_and_angle_that_was_typed() {
        const [model, view] = boxAndView();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        view.trigger("edit.split");
        near(tool.planePosition, 10);
        tool.planePosition = 5;
        near(tool.planePosition, 5);
        tool.keptSide = 2;
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.undoName, "Split");
        compare(model.objectCount, 1);
        near(model.selectionSize[2], 5);
        model.undo();

        // Leaning fully to the right, it cuts at a distance from the left of the plate.
        model.selectAll();
        const left = model.selectionPosition[0];
        view.trigger("edit.split");
        tool.leanRight = 90;
        tool.planePosition = left - 100;
        tryVerify(() => !tool.isWorking);
        verify(tool.problem !== "" && !tool.canApply);
        tool.planePosition = left + 4;
        tool.keptSide = 0;
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.objectCount, 2);
        compare(model.selectedCount, 2);
        model.undo();
    }

    // How many pixels of a picture `isWanted` returns true for. It takes red, green and blue.
    function pixelsOf(image: var, view: Viewport, isWanted: var): int {
        let count = 0;
        for (let y = 0; y < view.height; ++y) {
            for (let x = 0; x < view.width; ++x) {
                if (isWanted(image.red(x, y), image.green(x, y), image.blue(x, y)))
                    ++count;
            }
        }
        return count;
    }

    function test_shows_where_a_split_will_cut() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");

        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            backgroundColor: "white",
            gridColor: "white",
            objectColor: "#00ff00",
            selectionColor: "white",
            cutterColor: "#ff0000",
            xAxisColor: "white",
            yAxisColor: "white",
            zAxisColor: "white",
            edgeColor: "white"
        });
        view.trigger("insert.box");
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        view.trigger("view.zoom_to_selection");
        // Leaves room for pulling the sides apart.
        for (let i = 0; i < 4; ++i)
            view.trigger("camera.zoom_out");
        const isLine = (red, green, blue) => red > 200 && green < 60 && blue < 60;
        const isGreen = (red, green, blue) => green > 60 && red < 20 && blue < 20;
        const isFaint = (red, green, blue) => green > red + 15 && red > 60;
        const picture = () => {
            view.update();  // The last picture may already be up to date, and no other would come.
            verify(waitForRendering(view));
            return grabImage(view);
        };

        view.trigger("edit.split");
        tryVerify(() => tool.canApply);
        const both = picture();
        verify(pixelsOf(both, view, isLine) > 200);
        const whole = pixelsOf(both, view, isGreen);

        // Its position changes, and the picture with it, before there is a new result.
        tool.planePosition = 4;
        verify(tool.isWorking);
        verify(!both.equals(picture()));

        // The part that will be removed can still be seen, but is faint.
        tool.planePosition = 10;
        tool.keptSide = 2;
        const removed = picture();
        verify(pixelsOf(removed, view, isFaint) > 500);
        verify(pixelsOf(removed, view, isGreen) < whole * 0.9);

        // The two sides cover more of the view when they are apart, and nothing of the document moves.
        tool.keptSide = 0;
        tool.pullApart = 1;
        const height = model.selectionSize[2];
        const apart = picture();
        verify(pixelsOf(apart, view, isGreen) > whole * 1.2);
        near(model.selectionSize[2], height);
        tryVerify(() => tool.canApply);
        tool.apply();
        compare(model.objectCount, 2);
        near(model.selectionSize[2], height);
    }

    function test_dragging_moves_and_turns_the_plane() {
        const [model, view] = boxAndView();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        view.trigger("edit.split");
        const before = Array.from(model.selectionPosition);
        dragHandle(view, 2, 0, -12);
        verify(tool.planePosition > 11, tool.planePosition);
        near(tool.planePosition, Math.round(tool.planePosition));
        view.trigger("select.clear");
        // Escape first ends only the dragging.
        compare(tool.mode, 3);
        near(tool.planePosition, 10);
        release(view);
        // Around the front, seen from there.
        view.trigger("view.right");
        dragHandle(view, 0, 30, 30);
        release(view);
        verify(Math.abs(tool.leanBack) > 5, tool.leanBack);
        near(tool.leanRight, 0);
        // The object didn't move.
        near(model.selectionPosition[0], before[0]);
        compare(model.undoName, "Add Box");
    }

    function test_pan_keys_move_the_view_and_arrows_do_it_without_a_selection() {
        const [model, view] = boxAndView();
        const start = view.handlePosition(0);
        view.trigger("camera.pan_left");
        verify(view.handlePosition(0).x > start.x + 5);
        view.trigger("camera.pan_right");
        view.trigger("camera.pan_up");
        near(view.handlePosition(0).x, start.x, 0.01);
        verify(view.handlePosition(0).y > start.y + 5);
        view.trigger("camera.pan_down");

        const directions = [["left", 1, 0], ["right", -1, 0], ["back", 0, 1], ["front", 0, -1]];
        for (const [name, x, y] of directions) {
            const before = view.handlePosition(0);
            model.clearSelection();
            view.trigger("arrange.nudge_" + name);
            model.selectAll();
            const after = view.handlePosition(0);
            compare(Math.sign(Math.round(after.x - before.x)), x);
            compare(Math.sign(Math.round(after.y - before.y)), y);
        }
        compare(model.undoName, "Add Box");
        // With a selection, the same keys move it.
        view.trigger("arrange.nudge_left");
        compare(model.undoName, "Move");
    }

    function test_arrows_do_not_end_splitting() {
        const [model, view] = boxAndView();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.solidTool = tool;
        view.trigger("edit.split");
        view.trigger("arrange.nudge_left");
        compare(tool.mode, 3);
        compare(model.undoName, "Add Box");
    }

    // How dark the ground makes the view: 0 if there is nothing, and 1 if all is black.
    function darknessOf(image: var, view: Viewport): real {
        let sum = 0;
        let count = 0;
        for (let y = 1; y < view.height; y += 3) {
            for (let x = 1; x < view.width; x += 3) {
                sum += 255 - image.green(x, y);
                ++count;
            }
        }
        return sum / count / 255;
    }

    // From a view that is a millimeter high to one that is a kilometer high (roadmap, S11).
    function test_the_ground_stays_the_same_at_every_zoom() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");

        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            gridColor: "black",
            objectColor: "white",
            xAxisColor: "white",
            yAxisColor: "white",
            zAxisColor: "white"
        });
        UserSettings.designMode = true;
        verify(waitForRendering(view));
        for (let i = 0; i < 40; ++i)
            view.trigger("camera.zoom_in");
        let last = -1;
        // Of all pictures, so that both a gap and a sudden change are found.
        for (let i = 0; i < 80; ++i) {
            view.trigger("camera.zoom_out");
            verify(waitForRendering(view));
            const darkness = darknessOf(grabImage(view), view);
            verify(darkness > 0.02 && darkness < 0.06, `step ${i}: ${darkness}`);
            if (last >= 0)
                verify(Math.abs(darkness - last) < 0.008, `step ${i}: from ${last} to ${darkness}`);
            last = darkness;
        }
    }

    function test_new_objects_go_where_the_user_looks_in_design() {
        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        UserSettings.designMode = true;
        view.trigger("view.top");
        for (let i = 0; i < 40; ++i)
            view.trigger("camera.pan_left");
        view.trigger("insert.box");
        verify(model.selectionPosition[0] < -100, model.selectionPosition[0]);
        compare(model.selectionPosition[2], 0);
        // The same place on a plate isn't free to use.
        UserSettings.designMode = false;
        view.trigger("insert.box");
        verify(model.selectionPosition[0] > 0);
    }

    // Two boxes, of which the second is selected and 40.3 mm to the right and 7.3 mm behind.
    function twoBoxesFromAbove() {
        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        model.addBox();
        const first = Array.from(model.selectionPosition);
        model.addBox();
        model.moveSelectionTo(0, first[0] + 40.3);
        model.moveSelectionTo(1, first[1] + 7.3);
        view.trigger("view.top");
        return [model, view, first];
    }

    function test_dragging_snaps_to_other_objects() {
        const [model, view, first] = twoBoxesFromAbove();
        // A few steps back and forth, always near the same place as the other one.
        const drag = held => {
            const from = view.handlePosition(1);
            mousePress(view, from.x, from.y, Qt.LeftButton, held);
            let pixels = 0;
            // Until it is about in line with the first one.
            while (pixels < 100 && Math.abs(parseFloat(view.dragText.replace("−", "-")) || 0) < 7)
                mouseMove(view, from.x, from.y + ++pixels, -1, Qt.LeftButton, held);
            return () => mouseRelease(view, from.x, from.y + pixels, Qt.LeftButton, held);
        };
        drag(Qt.NoModifier)();
        near(model.selectionPosition[1], first[1]);
        compare(model.undoName, "Move");

        // Not with the key that turns snapping off, and not if the user doesn't want it.
        model.undo();
        drag(Qt.AltModifier)();
        verify(Math.abs(model.selectionPosition[1] - first[1]) > 1e-6);
        model.undo();
        view.trigger("arrange.snap_to_objects");
        verify(!UserSettings.snapsToObjects);
        drag(Qt.NoModifier)();
        // In steps of a millimeter, it can't get there.
        near(Math.abs(model.selectionPosition[1] - first[1]) % 1, 0.3);
    }

    function test_shows_what_a_drag_snaps_to() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");
        const [model, view, first] = twoBoxesFromAbove();
        view.activeHandleColor = "#00ffff";
        // Between the two boxes, where only the frame around both is.
        const lines = () => {
            view.update();
            verify(waitForRendering(view));
            const image = grabImage(view);
            const x = Math.round(view.width / 2);
            let count = 0;
            for (let y = 0; y < view.height; ++y) {
                for (let near = x - 3; near <= x + 3; ++near) {
                    if (image.red(near, y) < 120 && image.green(near, y) > 150 && image.blue(near, y) > 150)
                        ++count;
                }
            }
            return count;
        };
        compare(lines(), 0);
        const from = view.handlePosition(1);
        mousePress(view, from.x, from.y);
        for (let pixels = 1; pixels < 100 && Math.abs(parseFloat(view.dragText.replace("−", "-")) || 0) < 7; ++pixels)
            mouseMove(view, from.x, from.y + pixels);
        verify(lines() > 0);
        view.trigger("select.clear");
        compare(lines(), 0);
        mouseRelease(view, from.x, from.y);
    }

    function test_pushes_until_it_touches() {
        const [model, view, first] = twoBoxesFromAbove();
        let notice = "";
        model.arranged.connect(text => notice = text);
        view.trigger("arrange.push_left");
        compare(model.undoName, "Push Together");
        near(model.selectionPosition[0], first[0] + 20);
        near(model.selectionPosition[1], first[1] + 7.3);
        compare(notice, "");
        view.trigger("arrange.push_left");
        verify(notice.includes("already"), notice);
        view.trigger("arrange.push_back");
        verify(notice.includes("Nothing"), notice);
        model.undo();
        compare(model.undoName, "Move");
    }

    function test_dragging_snaps_to_the_lines_of_the_grid() {
        const model = createTemporaryObject(modelComponent, testCase);
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        UserSettings.designMode = true;
        UserSettings.snapsToGrid = true;
        UserSettings.groundStep = 25;
        model.addBox();
        model.moveSelectionTo(0, 103);
        view.trigger("view.top");
        const from = view.handlePosition(0);
        mouseDrag(view, from.x, from.y, 30, 0, Qt.LeftButton, Qt.NoModifier, 50);
        // An edge or the middle is on a line.
        const middle = model.selectionPosition[0];
        const half = model.selectionSize[0] / 2;
        verify(middle > 103);
        const away = [middle - half, middle, middle + half].map(x => Math.abs(x / 25 - Math.round(x / 25)));
        verify(Math.min(...away) < 1e-6, middle);
    }
}
