import QtQuick
import QtTest
import App

// Moving, turning, scaling and extruding in the mesh of one part.
TestCase {
    id: testCase

    name: "MeshChange"
    when: windowShown
    width: 700
    height: 700
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: editComponent

        MeshEditTool {}
    }

    Component {
        id: changeComponent

        MeshChangeTool {}
    }

    Component {
        id: barComponent

        MeshChangeBar {
            y: 420
        }
    }

    Component {
        id: viewComponent

        Viewport {
            width: 400
            height: 400
            backgroundColor: "white"
            gridColor: "white"
            objectColor: "red"
            selectionColor: "blue"
        }
    }

    readonly property int kX: 0
    readonly property int kZ: 2

    // One box of 20 mm in the middle, seen from above, with its top selected.
    function make(shape = "box"): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const edit = createTemporaryObject(editComponent, testCase, {
            document: model
        });
        const change = createTemporaryObject(changeComponent, testCase, {
            edit: edit
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            meshEditTool: edit,
            meshChangeTool: change
        });
        view.trigger("insert." + shape);
        view.trigger("view.top");
        view.trigger("edit.mesh");
        edit.enter(false);
        tryVerify(() => !edit.isWorking);
        edit.reach = MeshEditTool.Flat;
        mouseClick(view, 200, 180);
        compare(edit.count, 2);
        return [model, view, edit, change];
    }

    // The size of the object, from outside.
    function sizeOf(model: var, edit: var): var {
        edit.leaveAsItIs();
        const size = model.selectionSize;
        return [size[0], size[1], size[2]].map(number => Math.round(number * 1000) / 1000);
    }

    function dragHandle(view: var, handle: int, x: real, y: real) {
        const start = view.handlePosition(handle);
        verify(start.x > 0 && start.y > 0);
        mousePress(view, start.x, start.y);
        mouseMove(view, start.x + x / 2, start.y + y / 2, -1, Qt.LeftButton);
        mouseMove(view, start.x + x, start.y + y, -1, Qt.LeftButton);
        mouseRelease(view, start.x + x, start.y + y);
    }

    function test_numbers_move_what_is_selected() {
        const [model, view, edit, change] = make();
        view.trigger("arrange.move");
        compare(change.mode, MeshChangeTool.Move);
        verify(change.hasSelection && !change.isPending && !change.canApply);
        change.z = 5;
        verify(change.isPending);
        tryVerify(() => change.canApply);
        // Only shown so far.
        compare(model.undoName, "Add Box");
        change.apply();
        compare(model.undoName, "Move 2 triangles");
        compare(change.z, 0);
        verify(!change.isPending);
        // It is still selected, so that it can go on.
        tryCompare(edit, "count", 2);
        verify(change.hasSelection);
        change.x = 3;
        change.apply();
        tryCompare(model, "undoName", "Move 2 triangles");
        tryVerify(() => !change.isPending && !edit.isWorking);
        // Undoing brings the selection back as well.
        model.undo();
        tryCompare(edit, "count", 2);
        compare(sizeOf(model, edit), [20, 20, 25]);
        view.trigger("arrange.move");
        compare(change.mode, MeshChangeTool.Off);
    }

    function test_the_same_key_ends_it() {
        const [model, view, edit, change] = make();
        view.trigger("arrange.rotate");
        compare(change.mode, MeshChangeTool.Rotate);
        view.trigger("arrange.scale");
        compare(change.mode, MeshChangeTool.Scale);
        compare(change.x, 100);
        view.trigger("arrange.scale");
        compare(change.mode, MeshChangeTool.Off);
        // It also ends with the mode.
        view.trigger("mesh.extrude");
        edit.leaveAsItIs();
        compare(change.mode, MeshChangeTool.Off);
    }

    function test_turns_and_scales() {
        const [model, view, edit, change] = make();
        view.trigger("arrange.scale");
        change.x = 50;
        compare(change.y, 50);
        change.isProportional = false;
        change.y = 200;
        compare(change.x, 50);
        change.x = -5;
        verify(change.x > 0);
        change.x = 50;
        change.apply();
        tryCompare(model, "undoName", "Scale 2 triangles");
        tryVerify(() => change.hasSelection);
        compare(change.y, 100);
        view.trigger("arrange.rotate");
        change.z = 90;
        change.apply();
        tryCompare(model, "undoName", "Rotate 2 triangles");
        // The top is 10 by 40 now, and turned.
        compare(sizeOf(model, edit), [40, 20, 20]);
    }

    function test_dragging_a_handle_is_one_step() {
        const [model, view, edit, change] = make();
        view.trigger("arrange.move");
        dragHandle(view, kX, 60, 0);
        tryCompare(model, "undoName", "Move 2 triangles");
        tryVerify(() => change.hasSelection);
        const size = sizeOf(model, edit);
        verify(size[0] > 22);
        compare(size[1], 20);
        compare(size[2], 20);
        model.undo();
        compare(model.undoName, "Add Box");
    }

    function test_the_surroundings_follow() {
        const [model, view, edit, change] = make("sphere");
        view.trigger("arrange.move");
        change.z = 5;
        tryVerify(() => change.canApply);
        change.reach = 10;
        tryVerify(() => change.canApply);
        change.apply();
        const height = sizeOf(model, edit)[2];
        // The very top is only beside what is selected.
        verify(height > 24.5 && height < 25);
    }

    function test_extrudes_with_the_arrow() {
        const [model, view, edit, change] = make();
        view.trigger("mesh.extrude");
        view.trigger("view.front");
        fuzzyCompare(change.directionZ, 1, 1e-6);
        dragHandle(view, kZ, 0, -60);
        verify(change.distance > 2);
        // It waits, as the number may still be changed.
        compare(model.undoName, "Add Box");
        change.distance = 5;
        // Something else can't be selected meanwhile.
        mouseClick(view, 200, 200);
        verify(change.problem !== "");
        tryVerify(() => change.canApply);
        change.apply();
        compare(model.undoName, "Extrude 2 triangles");
        tryVerify(() => change.hasSelection);
        compare(edit.count, 2);
        compare(change.distance, 0);
        compare(sizeOf(model, edit), [20, 20, 25]);
    }

    function test_extrudes_in_any_direction() {
        const [model, view, edit, change] = make();
        view.trigger("mesh.extrude");
        change.distance = 10;
        change.way = MeshChangeTool.X;
        compare(change.directionX, 1);
        change.way = MeshChangeTool.Free;
        compare(change.directionX, 1);
        change.directionZ = 1;
        compare(change.way, MeshChangeTool.Free);
        tryVerify(() => change.canApply);
        // Without a direction there is nothing to do.
        change.directionX = 0;
        change.directionZ = 0;
        verify(!change.isPending);
        verify(change.problem !== "");
        change.directionX = 3;
        change.directionZ = 4;
        tryVerify(() => change.canApply);
        change.apply();
        compare(sizeOf(model, edit), [26, 20, 28]);
    }

    function test_an_edge_or_the_view_gives_the_direction() {
        const [model, view, edit, change] = make();
        view.trigger("mesh.extrude");
        change.way = MeshChangeTool.View;
        fuzzyCompare(change.directionZ, 1, 1e-6);
        change.distance = 4;
        change.way = MeshChangeTool.Edge;
        verify(change.isChoosingEdge && !change.isPending);
        // The right edge of the top goes along y.
        mouseClick(view, 200 + sideOf(view), 170);
        verify(!change.isChoosingEdge);
        fuzzyCompare(Math.abs(change.directionY), 1, 1e-6);
        verify(change.isPending);
        // One step back at a time.
        view.trigger("select.clear");
        verify(!change.isPending);
        compare(change.mode, MeshChangeTool.Extrude);
        view.trigger("select.clear");
        compare(change.mode, MeshChangeTool.Off);
        compare(edit.count, 2);
        view.trigger("select.clear");
        compare(edit.count, 0);
        verify(edit.isEditing);
    }

    // How far the edge of the top is from the middle, in pixels, less a few.
    function sideOf(view: var): real {
        const image = grabImage(view);
        for (let x = 399; x > 200; --x) {
            if (image.red(x, 170) !== 255 || image.green(x, 170) !== 255)
                return x - 200 - 3;
        }
        return 0;
    }

    function test_single_vertices_get_a_face() {
        const [model, view, edit, change] = make();
        view.trigger("mesh.vertices");
        edit.reach = MeshEditTool.One;
        mouseClick(view, 200 + sideOf(view), 170);
        compare(edit.count, 1);
        view.trigger("mesh.extrude");
        verify(change.makesTips);
        change.tipSize = 2;
        change.way = MeshChangeTool.Z;
        change.distance = 7;
        change.apply();
        tryCompare(model, "undoName", "Extrude 1 vertex");
        tryVerify(() => !edit.isWorking);
        compare(edit.count, 1);
        compare(sizeOf(model, edit), [20, 20, 27]);
    }

    function test_leaving_keeps_what_is_shown() {
        const [model, view, edit, change] = make();
        view.trigger("mesh.extrude");
        change.distance = 5;
        tryVerify(() => change.canApply);
        view.trigger("mesh.leave");
        tryVerify(() => !edit.isActive);
        compare(model.undoName, "Extrude 2 triangles");
        compare(Math.round(model.selectionSize[2]), 25);
    }

    function test_bar_shows_and_sets_the_numbers() {
        const [model, view, edit, change] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: change
        });
        view.trigger("arrange.move");
        waitForPolish(testCase.Window.window);
        const z = findChild(bar, "meshChangeZ") as NumberField;
        verify(z.visible);
        mouseClick(z);
        z.selectAll();
        keyClick(Qt.Key_4);
        keyClick(Qt.Key_Return);
        compare(change.z, 4);
        verify(bar.hasKeyboard);
        const apply = findChild(bar, "meshChangeApply") as PushButton;
        tryVerify(() => apply.enabled);
        mouseClick(apply);
        compare(model.undoName, "Move 2 triangles");
        view.trigger("mesh.extrude");
        verify(!z.visible);
        tryVerify(() => change.hasSelection);
        const way = findChild(bar, "meshChangeWay") as Item;
        verify(way.visible);
        verify(!(findChild(bar, "meshChangeDirectionX") as Item).visible);
        change.way = MeshChangeTool.Free;
        verify((findChild(bar, "meshChangeDirectionX") as Item).visible);
        verify(!(findChild(bar, "meshChangeTip") as Item).visible);
        verify(!(findChild(bar, "meshChangeSolid") as Item).visible);
        mouseClick(findChild(bar, "meshChangeCancel"));
        compare(change.mode, MeshChangeTool.Off);
        // Before its tool.
        bar.destroy();
        wait(0);
    }

    // Starts one of those without handles.
    function start(view: var, change: var, action: string) {
        view.trigger(action);
        tryVerify(() => change.canApply);
    }

    function test_merges_what_is_selected() {
        const [model, view, edit, change] = make();
        start(view, change, "mesh.merge");
        verify(change.summary.includes("6"));
        // They are 20 mm from each other.
        change.mergesAll = false;
        change.mergeDistance = 1;
        tryVerify(() => !change.isWorking);
        verify(!change.canApply && change.problem !== "");
        change.mergesAll = true;
        tryVerify(() => change.canApply);
        change.apply();
        compare(model.undoName, "Merge 2 triangles");
        // Unlike moving, it isn't done again right away.
        compare(change.mode, MeshChangeTool.Off);
        model.undo();
        tryCompare(edit, "count", 2);
    }

    function test_lines_up_vertices() {
        const [model, view, edit, change] = make("sphere");
        view.trigger("select.all");
        view.trigger("mesh.line_up");
        change.lineUpTo = 3;
        tryVerify(() => change.canApply);
        change.apply();
        compare(model.undoName.split(" ")[0], "Line");
        compare(sizeOf(model, edit)[2], 0);
    }

    function test_adds_faces_where_some_were_deleted() {
        const [model, view, edit, change] = make();
        view.trigger("edit.delete");
        tryCompare(model, "undoName", "Delete 2 triangles");
        tryVerify(() => edit.isEditing && !edit.isWorking);
        view.trigger("mesh.edges");
        view.trigger("select.all");
        // Only four of all these edges are open.
        start(view, change, "mesh.add_faces");
        change.apply();
        compare(sizeOf(model, edit), [20, 20, 20]);
    }

    function test_divides_simplifies_and_smooths_an_area() {
        const [model, view, edit, change] = make();
        start(view, change, "mesh.divide");
        change.times = 3;
        tryVerify(() => change.canApply);
        change.apply();
        compare(model.undoName, "Divide 2 triangles");
        tryCompare(edit, "count", 128);
        // Flat, so most of it isn't needed.
        view.trigger("mesh.simplify");
        change.keptPercent = 25;
        tryVerify(() => change.canApply);
        change.apply();
        compare(model.undoName, "Simplify 128 triangles");
        tryVerify(() => edit.count > 0 && edit.count <= 64);
        // Also for flat things there is an answer.
        view.trigger("mesh.smooth");
        tryVerify(() => !change.isWorking);
        verify(change.canApply || change.problem !== "");
        view.trigger("select.clear");
        compare(change.mode, MeshChangeTool.Off);
        verify(edit.count > 0);
        compare(sizeOf(model, edit), [20, 20, 20]);
    }

    function test_makes_even_triangles_of_an_area() {
        const [model, view, edit, change] = make();
        start(view, change, "mesh.remesh");
        // The length that keeps the count comes first.
        tryVerify(() => change.edgeLength > 10);
        change.edgeLength = 2;
        tryVerify(() => change.canApply);
        compare(change.edgeLength, 2);
        verify(change.summary.includes("moves by up to"), change.summary);
        // Finer than can be worked with, and then a moderate one before that is done.
        change.edgeLength = 0.0001;
        verify(change.edgeLength > 0.001);
        change.keepsSharp = false;
        change.edgeLength = 2.5;
        tryVerify(() => change.canApply && !change.isWorking, 20000);
        change.apply();
        compare(model.undoName, "Remesh 2 triangles");
        tryVerify(() => edit.count > 100 && edit.count < 220);
        compare(sizeOf(model, edit), [20, 20, 20]);
        // Another time, it starts with the usual one again.
        view.trigger("mesh.remesh");
        tryVerify(() => change.edgeLength > 1.5 && change.edgeLength < 3.5);
    }

    function test_clicks_wait_while_something_is_shown() {
        const [model, view, edit, change] = make();
        start(view, change, "mesh.divide");
        mouseClick(view, 200, 200);
        compare(edit.count, 2);
        verify(change.problem !== "");
        view.trigger("select.clear");
        compare(change.mode, MeshChangeTool.Off);
        compare(edit.count, 2);
        compare(model.undoName, "Add Box");
    }
}
