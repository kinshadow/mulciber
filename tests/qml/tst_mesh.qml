import QtQuick
import QtTest
import App

// Selecting and deleting in the mesh of one part.
TestCase {
    id: testCase

    name: "Mesh"
    when: windowShown
    width: 400
    height: 500
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: shellsComponent

        MeshShellModel {}
    }

    Component {
        id: toolComponent

        MeshEditTool {}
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

    Component {
        id: spyComponent

        SignalSpy {}
    }

    // One object in the middle, seen from above, whose mesh is being edited.
    function make(shape: string): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            meshEditTool: tool
        });
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("edit.mesh");
        verify(tool.isActive && !tool.isEditing);
        verify(tool.losesSettings);
        tool.enter(false);
        verify(tool.isEditing);
        tryVerify(() => !tool.isWorking);
        return [model, view, tool];
    }

    function drag(view: var, fromX: real, fromY: real, toX: real, toY: real) {
        mousePress(view, fromX, fromY, Qt.LeftButton, Qt.ShiftModifier);
        mouseMove(view, (fromX + toX) / 2, (fromY + toY) / 2, -1, Qt.LeftButton);
        mouseMove(view, toX, toY, -1, Qt.LeftButton);
        mouseRelease(view, toX, toY, Qt.LeftButton, Qt.ShiftModifier);
    }

    function test_clicks_select_each_kind() {
        const [model, view, tool] = make("box");
        compare(model.selectedCount, 0);
        mouseClick(view, 200, 140);
        compare(tool.count, 1);
        compare(tool.summary, "1 triangle");
        // The rest stays with the other key, and a second click takes it away again.
        view.trigger("view.front");
        mouseClick(view, 200, 140, Qt.LeftButton, Qt.ControlModifier);
        compare(tool.count, 2);
        mouseClick(view, 200, 140, Qt.LeftButton, Qt.ControlModifier);
        compare(tool.count, 1);
        tool.reach = MeshEditTool.Flat;
        mouseClick(view, 200, 140);
        compare(tool.count, 2);
        // What was selected goes along to another kind.
        view.trigger("mesh.vertices");
        compare(tool.count, 4);
        view.trigger("mesh.edges");
        compare(tool.count, 5);
        view.trigger("mesh.shells");
        compare(tool.count, 1);
        view.trigger("mesh.edges");
        compare(tool.count, 18);
        tool.reach = MeshEditTool.Loop;
        mouseClick(view, 200, 140);
        compare(tool.count, 1);
        // Beside the object, a click takes all of it away.
        mouseClick(view, 5, 5);
        compare(tool.count, 0);
        compare(tool.summary, "");
        verify(tool.isEditing);
    }

    function test_commands_change_the_selection() {
        const [model, view, tool] = make("box");
        mouseClick(view, 200, 140);
        view.trigger("select.invert");
        compare(tool.count, 11);
        view.trigger("select.all");
        compare(tool.count, 12);
        view.trigger("mesh.shrink");
        compare(tool.count, 12);
        mouseClick(view, 200, 140);
        view.trigger("mesh.connected");
        compare(tool.count, 12);
        mouseClick(view, 200, 140);
        view.trigger("mesh.grow");
        const grown = tool.count;
        verify(grown > 5 && grown < 12, grown);
        // First the selection goes, and then the mode.
        view.trigger("select.clear");
        compare(tool.count, 0);
        verify(tool.isEditing);
        view.trigger("select.clear");
        verify(!tool.isActive);
        compare(model.selectedCount, 1);
    }

    function test_a_box_selects_what_is_seen_or_everything() {
        const [model, view, tool] = make("box");
        drag(view, 2, 2, 398, 298);
        compare(tool.count, 2);
        tool.takesHidden = true;
        drag(view, 2, 2, 398, 298);
        compare(tool.count, 12);
        tool.takesHidden = false;
        mouseClick(view, 5, 5);
        view.trigger("view.front");
        mouseClick(view, 200, 140);
        tool.isAdding = true;
        view.trigger("view.top");
        drag(view, 2, 2, 398, 298);
        compare(tool.count, 3);
        compare(model.selectedCount, 0);
    }

    function test_a_lasso_takes_less_than_the_box_around_it() {
        const [model, view, tool] = make("sphere");
        drag(view, 150, 100, 250, 200);
        const inBox = tool.count;
        verify(inBox > 20, inBox);
        view.trigger("mesh.lasso");
        verify(tool.hasLasso);
        compare(tool.count, inBox);
        // A diamond with the same width and height.
        mousePress(view, 200, 100, Qt.LeftButton, Qt.ShiftModifier);
        for (const [x, y] of [[225, 125], [250, 150], [225, 175], [200, 200], [175, 175], [150, 150], [176, 124]])
            mouseMove(view, x, y, -1, Qt.LeftButton);
        verify(view.lasso.length >= 7, view.lasso.length);
        compare(view.selectionBox, Qt.rect(0, 0, 0, 0));
        mouseRelease(view, 176, 124, Qt.LeftButton, Qt.ShiftModifier);
        compare(view.lasso.length, 0);
        const inLasso = tool.count;
        verify(inLasso > inBox * 0.25 && inLasso < inBox * 0.7, inLasso);
        // One step, as with a box.
        tool.undoSelecting();
        compare(tool.count, inBox);
        // A line without an area takes nothing. The other kinds of drags stay as they are.
        drag(view, 150, 100, 250, 200);
        compare(tool.count, 0);
        view.trigger("mesh.lasso");
        drag(view, 150, 100, 250, 200);
        compare(tool.count, inBox);
        compare(model.selectedCount, 0);
    }

    function test_triangles_are_found_by_their_size() {
        const [model, view, tool] = make("box");
        // Of 20 mm, so the sides are 20 and 28.3 mm long.
        tool.selectTriangles(MeshEditTool.AllSidesShorter, 28);
        verify(tool.problem !== "" && tool.count === 0);
        tool.selectTriangles(MeshEditTool.AllSidesShorter, 29);
        compare(tool.problem, "");
        compare(tool.count, 12);
        tool.selectTriangles(MeshEditTool.AnySideLonger, 29);
        compare(tool.count, 0);
        tool.kind = MeshEditTool.Vertices;
        tool.selectTriangles(MeshEditTool.AnySideLonger, 28);
        compare(tool.summary, "12 triangles");
        // Together with what is selected.
        tool.unselectAll();
        mouseClick(view, 200, 140);
        tool.isAdding = true;
        tool.selectTriangles(MeshEditTool.AllSidesShorter, 1);
        compare(tool.count, 1);
    }

    function test_a_saved_selection_follows_the_mesh() {
        const [model, view, tool] = make("box");
        const asked = createTemporaryObject(spyComponent, testCase, {
            target: tool,
            signalName: "saveAsked"
        });
        view.trigger("mesh.save_selection");
        compare(asked.count, 0);
        tool.reach = MeshEditTool.Flat;
        mouseClick(view, 200, 140);
        view.trigger("mesh.save_selection");
        compare(asked.count, 1);
        compare(tool.freeName(), "Selection 1");
        tool.saveSelection("  Top ");
        verify(tool.isNameUsed("Top"));
        view.trigger("view.front");
        mouseClick(view, 200, 140);
        view.trigger("mesh.edges");
        tool.saveSelection("Front");
        compare(tool.saved.map(one => one.name), ["Top", "Front"]);
        compare(tool.saved.map(one => one.summary), ["2 triangles", "5 edges"]);

        // With the kind that it had.
        tool.selectSaved(0, "select.click");
        compare(tool.summary, "2 triangles");
        tool.selectSaved(1, "select.toggle");
        compare(tool.summary, "9 edges");
        tool.undoSelecting();
        compare(tool.summary, "2 triangles");

        view.trigger("edit.delete");
        tryVerify(() => !tool.isWorking && tool.saved[0].isEmpty);
        compare(tool.saved[1].summary, "5 edges");
        tool.selectSaved(0, "select.click");
        compare(tool.count, 0);
        tool.selectSaved(1, "select.click");
        compare(tool.count, 5);
        model.undo();
        tryVerify(() => !tool.isWorking && !tool.saved[0].isEmpty);
        tool.selectSaved(0, "select.click");
        compare(tool.summary, "2 triangles");

        // The same name again.
        tool.selectAll();
        tool.saveSelection("Top");
        compare(tool.saved.map(one => one.summary), ["12 triangles", "5 edges"]);
        tool.removeSaved(0);
        compare(tool.saved.map(one => one.name), ["Front"]);
        tool.leaveAsItIs();
        compare(tool.saved.length, 0);
    }

    function sweep(view: var, fromX: real, toX: real, modifiers: int) {
        mousePress(view, fromX, 150, Qt.LeftButton, modifiers);
        // A single jump leaves no gap.
        mouseMove(view, toX, 150, -1, Qt.LeftButton, modifiers);
    }

    function test_the_brush_selects_and_unselects_data(): var {
        return [
            {
                tag: "vertices",
                action: "mesh.vertices"
            },
            {
                tag: "edges",
                action: "mesh.edges"
            },
            {
                tag: "triangles",
                action: "mesh.triangles"
            }
        ];
    }

    function test_the_brush_selects_and_unselects(data: var) {
        const [model, view, tool] = make("sphere");
        view.trigger(data.action);
        view.trigger("mesh.brush");
        compare(tool.reach, MeshEditTool.Brush);
        sweep(view, 170, 230, Qt.NoModifier);
        const step = model.undoName;
        mouseRelease(view, 230, 150, Qt.LeftButton);
        const swept = tool.count;
        verify(swept > 10, swept);
        // Another sweep adds, and what was selected already doesn't change.
        sweep(view, 170, 260, Qt.NoModifier);
        mouseRelease(view, 260, 150, Qt.LeftButton);
        const more = tool.count;
        verify(more > swept, more);
        sweep(view, 200, 260, Qt.ControlModifier);
        mouseRelease(view, 260, 150, Qt.LeftButton, Qt.ControlModifier);
        const less = tool.count;
        verify(less > 0 && less < swept, less);
        // Each sweep is one step.
        tool.undoSelecting();
        compare(tool.count, more);
        tool.undoSelecting();
        compare(tool.count, swept);
        tool.undoSelecting();
        compare(tool.count, 0);
        verify(!tool.canUndoSelecting);
        for (const count of [swept, more, less]) {
            tool.redoSelecting();
            compare(tool.count, count);
        }
        verify(!tool.canRedoSelecting);
        compare(model.undoName, step);
        // The whole width of the ball, with its back.
        tool.takesHidden = true;
        tool.brushSize = 1000;
        sweep(view, 200, 201, Qt.NoModifier);
        mouseRelease(view, 201, 150, Qt.LeftButton);
        view.trigger("select.invert");
        compare(tool.count, 0);
        // Another way of selecting comes back when the brush goes.
        view.trigger("mesh.brush");
        compare(tool.reach, MeshEditTool.One);
    }

    function test_the_brush_shows_its_size_and_can_be_given_up() {
        const [, view, tool] = make("sphere");
        // Until it is drawn, a view can lose the pointer again.
        waitForRendering(view);
        mouseMove(view, 210, 150);
        compare(view.brushCircle.width, 0);
        view.trigger("mesh.brush");
        compare(view.brushCircle, Qt.rect(190, 130, 40, 40));
        view.trigger("mesh.brush_bigger");
        compare(tool.brushSize, 48);
        compare(view.brushCircle, Qt.rect(186, 126, 48, 48));
        view.trigger("mesh.brush_smaller");
        compare(tool.brushSize, 40);
        mouseWheel(view, 210, 150, 0, 120, Qt.NoButton, Qt.ShiftModifier);
        compare(tool.brushSize, 48);
        mouseWheel(view, 210, 150, 0, -120, Qt.NoButton, Qt.ShiftModifier);
        compare(tool.brushSize, 40);
        mouseClick(view, 200, 150);
        const count = tool.count;
        verify(count > 0);
        // It shows what is swept before the button is released.
        sweep(view, 200, 250, Qt.NoModifier);
        tryVerify(() => tool.count > count);
        compare(view.brushCircle, Qt.rect(230, 130, 40, 40));
        view.trigger("select.clear");
        compare(tool.count, count);
        mouseMove(view, 170, 150, -1, Qt.LeftButton);
        mouseRelease(view, 170, 150, Qt.LeftButton);
        compare(tool.count, count);
        // Beside the mesh, the same drag turns the view, and a click changes nothing.
        const before = grabImage(view);
        mouseClick(view, 5, 5);
        compare(tool.count, count);
        mousePress(view, 5, 5);
        mouseMove(view, 30, 40, -1, Qt.LeftButton);
        mouseMove(view, 60, 60, -1, Qt.LeftButton);
        mouseRelease(view, 60, 60);
        compare(tool.count, count);
        tryVerify(() => !grabImage(view).equals(before));
        view.trigger("mesh.leave");
        compare(view.brushCircle.width, 0);
    }

    function test_undoing_goes_from_the_selection_to_the_mesh() {
        const [model, view, tool] = make("box");
        const step = model.undoName;
        mouseClick(view, 200, 140);
        view.trigger("mesh.edges");
        compare(tool.count, 3);
        tool.undoSelecting();
        compare(tool.kind, MeshEditTool.Triangles);
        compare(tool.count, 1);
        view.trigger("edit.delete");
        tryVerify(() => !tool.isWorking && model.undoName !== step);
        // What was selected in the mesh before can't come back in this one.
        verify(!tool.canUndoSelecting);
        verify(!tool.canRedoSelecting);
        model.undo();
        tryCompare(tool, "count", 1);
        verify(!tool.canUndoSelecting);
        compare(model.undoName, step);
    }

    function test_deleting_is_one_step_and_leaving_asks() {
        const [model, view, tool] = make("box");
        const broken = createTemporaryObject(spyComponent, testCase, {
            target: tool,
            signalName: "brokenFound"
        });
        mouseClick(view, 200, 140);
        view.trigger("edit.delete");
        tryCompare(model, "triangleCount", 11);
        compare(model.undoName, "Delete 1 triangle");
        tryVerify(() => !tool.isWorking);
        compare(tool.count, 0);
        view.trigger("mesh.leave");
        tryCompare(broken, "count", 1);
        verify(tool.isEditing);
        // Taking it back makes it whole, also inside the mode.
        model.undo();
        verify(tool.isEditing);
        compare(model.triangleCount, 12);
        tryVerify(() => !tool.isWorking);
        view.trigger("mesh.leave");
        tryVerify(() => !tool.isActive);
        compare(broken.count, 1);
        compare(model.selectedCount, 1);
    }

    function test_deleting_everything_is_refused() {
        const [model, view, tool] = make("box");
        view.trigger("select.all");
        view.trigger("edit.delete");
        tryVerify(() => tool.problem !== "");
        compare(model.triangleCount, 12);
        compare(tool.count, 12);
        verify(tool.isEditing);
    }

    function test_the_mode_ends_when_something_else_begins() {
        const [model, view, tool] = make("box");
        view.trigger("insert.sphere");
        verify(!tool.isActive);
        compare(model.selectedCount, 1);
        view.trigger("edit.mesh");
        tool.enter(false);
        verify(tool.isEditing);
        model.undo();  // Its part is gone.
        verify(!tool.isActive);
    }

    function test_a_copy_can_be_made_separate() {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            meshEditTool: tool
        });
        model.open(Qt.resolvedUrl("../data/two_copies.3mf"));
        tryCompare(model, "objectCount", 2);
        const triangles = model.triangleCount;
        view.trigger("view.zoom_to_fit");
        view.trigger("view.top");
        const start = () => {
            view.trigger("select.clear");
            view.trigger("edit.mesh");
            // One of them is at each side.
            mouseClick(view, 300, 150);
            compare(tool.copyCount, 2);
            verify(!tool.isEditing && !tool.losesSettings);
        };
        const deleteOne = () => {
            tryVerify(() => !tool.isWorking);
            mouseClick(view, 300, 150);
            compare(tool.count, 1);
            view.trigger("edit.delete");
            tryVerify(() => !tool.isWorking && tool.count === 0);
        };
        start();
        tool.enter(false);
        deleteOne();
        compare(model.triangleCount, triangles - 2);
        model.undo();
        tool.isActive = false;
        start();
        tool.enter(true);
        compare(model.undoName, "Make Copy Separate");
        deleteOne();
        compare(model.triangleCount, triangles - 1);
        compare(model.objectCount, 2);
    }

    // Two boxes in one mesh, and the tool that edits it, with a list of its shells.
    function editTwoShells(): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const list = createTemporaryObject(shellsComponent, testCase, {
            tool: tool
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            meshEditTool: tool
        });
        model.open(Qt.resolvedUrl("../data/two_shells.stl"));
        tryCompare(model, "objectCount", 1);
        view.trigger("select.all");
        view.trigger("edit.mesh");
        tryCompare(list, "count", 2);
        return {
            model: model,
            tool: tool,
            list: list,
            view: view
        };
    }

    function test_the_list_shows_and_selects_shells() {
        const made = editTwoShells();
        const [list, tool] = [made.list, made.tool];
        const roles = ["name", "size", "detail", "triangles", "isFaulty"];
        const text = (row, role) => list.data(list.index(row, 0), Qt.UserRole + roles.indexOf(role));
        // The largest is first, though it is second in the file.
        compare(text(0, "size"), "20 × 20 × 20 mm · 8.00 cm³");
        compare(text(1, "size"), "2 × 2 × 2 mm");
        verify(!text(0, "isFaulty") && text(1, "isFaulty"));
        compare(text(1, "detail"), "1 hole");

        list.activate(0, "select.click");
        compare(tool.summary, "1 shell");
        compare(tool.kind, MeshEditTool.Shells);
        compare(list.firstSelected, 0);
        list.activate(1, "select.toggle");
        compare(tool.count, 2);
        list.activate(0, "select.toggle");
        compare(list.firstSelected, 1);

        tool.selectShells(MeshEditTool.Small, 1);
        verify(tool.problem !== "" && tool.count === 0);
        tool.selectShells(MeshEditTool.Small, 5);
        verify(tool.problem === "" && list.firstSelected === 1);
        tool.selectShells(MeshEditTool.Cavities, 5);
        verify(tool.problem !== "" && tool.count === 0);
    }

    function test_a_shell_becomes_an_object() {
        const made = editTwoShells();
        const [model, list, tool, view] = [made.model, made.list, made.tool, made.view];
        const asked = createTemporaryObject(spyComponent, testCase, {
            target: tool,
            signalName: "extractAsked"
        });
        view.trigger("mesh.extract");
        compare(asked.count, 0);
        list.activate(1, "select.click");
        view.trigger("mesh.extract");
        compare(asked.count, 1);
        const triangles = model.triangleCount;
        tool.extract();
        tryCompare(model, "objectCount", 2);
        verify(tool.isEditing);
        compare(model.triangleCount, triangles);
        compare(model.undoName, "Extract 1 shell");
        tryCompare(list, "count", 1);

        // All that is left can only be copied.
        list.activate(0, "select.click");
        verify(tool.extractsAll);
        tool.extract();
        tryVerify(() => !tool.isWorking && tool.problem !== "");
        tool.keepsOriginal = true;
        tool.extractsParts = true;
        tool.extract();
        tryCompare(model, "triangleCount", triangles + 12);
        compare(model.objectCount, 2);
        model.undo();
        model.undo();
        compare(model.objectCount, 1);
        tryCompare(list, "count", 2);
    }

    function test_vertices_take_the_triangles_between_them() {
        const made = editTwoShells();
        const [list, tool, view] = [made.list, made.tool, made.view];
        list.activate(0, "select.click");
        view.trigger("mesh.vertices");
        compare(tool.count, 8);
        compare(tool.extractCount, 12);
        // One corner has only triangles that go on to others.
        view.trigger("select.clear");
        view.trigger("view.top");
        view.trigger("view.zoom_to_fit");
        mouseClick(view, 200, 150);
        compare(tool.count, 1);
        compare(tool.extractCount, 0);
        tool.takesTouching = true;
        verify(tool.extractCount > 0 && !tool.extractsAll);
    }

    function test_with_nothing_selected_the_part_is_clicked() {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const asked = createTemporaryObject(spyComponent, testCase, {
            target: tool,
            signalName: "asked"
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            meshEditTool: tool
        });
        view.trigger("insert.box");
        view.trigger("view.top");
        view.trigger("select.clear");
        view.trigger("edit.mesh");
        verify(tool.isActive && !tool.isEditing);
        compare(asked.count, 0);
        mouseClick(view, 5, 5);
        compare(asked.count, 0);
        mouseClick(view, 200, 150);
        compare(asked.count, 1);
        compare(tool.name, "Box");
        tool.isActive = false;
        verify(!tool.isActive);
        compare(model.undoName, "Add Box");
    }
}
