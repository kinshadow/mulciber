import QtQuick
import QtTest
import App

// Stepping through the faults of a mesh, and repairing them one by one or all together.
TestCase {
    id: testCase

    name: "MeshFaults"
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
        id: faultsComponent

        MeshFaultModel {}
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

    Component {
        id: barComponent

        MeshChangeBar {
            y: 420
        }
    }

    Component {
        id: panelComponent

        MeshPanel {
            x: 440
            width: 240
            height: 690
        }
    }

    // By itself: a box, and a small one without one triangle on its left.
    function make(file = "two_shells.stl"): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const edit = createTemporaryObject(editComponent, testCase, {
            document: model
        });
        const change = createTemporaryObject(changeComponent, testCase, {
            edit: edit
        });
        const faults = createTemporaryObject(faultsComponent, testCase, {
            tool: edit
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            meshEditTool: edit,
            meshChangeTool: change,
            meshFaults: faults
        });
        model.open(Qt.resolvedUrl("../data/" + file));
        tryCompare(model, "objectCount", 1);
        view.trigger("select.all");
        view.trigger("edit.mesh");
        tryCompare(faults, "isChecked", true);
        return {
            model: model,
            edit: edit,
            change: change,
            faults: faults,
            view: view
        };
    }

    function textOf(faults: var, row: int): string {
        return faults.data(faults.index(row, 0));
    }

    // Deletes a triangle in the bottom of the large box.
    function makeSecondHole(made: var) {
        made.view.trigger("view.bottom");
        waitForRendering(made.view);
        made.edit.kind = MeshEditTool.Triangles;
        mouseClick(made.view, 205, 190);
        compare(made.edit.count, 1);
        made.view.trigger("edit.delete");
        tryVerify(() => made.faults.isChecked && textOf(made.faults, 0) === "Holes: 2");
    }

    function test_steps_through_the_faults() {
        const made = make();
        const [edit, faults, view] = [made.edit, made.faults, made.view];
        compare(faults.count, 1);
        compare(textOf(faults, 0), "Holes: 1");
        compare(faults.currentText, "");
        makeSecondHole(made);

        view.trigger("view.top");
        view.trigger("mesh.next_fault");
        compare(faults.currentText, "Hole 1 of 2");
        compare(faults.currentRow, 0);
        compare(edit.summary, "3 edges");
        compare(view.azimuth, 0);
        view.trigger("mesh.next_fault");
        compare(faults.currentText, "Hole 2 of 2");
        // It is on the left, so it can't be seen from above.
        fuzzyCompare(view.azimuth, -65, 0.1);
        view.trigger("mesh.next_fault");
        compare(faults.currentText, "Hole 1 of 2");
        view.trigger("mesh.previous_fault");
        compare(faults.currentText, "Hole 2 of 2");
        // A step of selecting, as any other.
        edit.undoSelecting();
        verify(edit.canRedoSelecting);
    }

    function test_fills_one_hole_or_all() {
        const made = make();
        const [model, edit, change, faults, view] = [made.model, made.edit, made.change, made.faults, made.view];
        makeSecondHole(made);
        view.trigger("mesh.next_fault");
        view.trigger("mesh.fill_holes");
        verify(change.isRepair && change.hasSelection);
        tryVerify(() => change.canApply);
        compare(change.summary, "Holes that are filled: 1.");
        // The other one, without leaving.
        view.trigger("mesh.next_fault");
        tryVerify(() => change.canApply);
        change.apply();
        compare(model.undoName, "Fill Holes");
        compare(change.mode, MeshChangeTool.Off);
        // What is new is selected.
        tryCompare(edit, "summary", "1 triangle");
        tryVerify(() => faults.isChecked && textOf(faults, 0) === "Holes: 1");

        model.undo();
        tryVerify(() => faults.isChecked && textOf(faults, 0) === "Holes: 2");
        edit.unselectAll();
        view.trigger("mesh.fill_holes");
        for (const filling of [2, 1, 0]) {
            change.filling = filling;
            tryVerify(() => change.canApply);
            compare(change.summary, "Holes that are filled: 2.");
        }
        change.longestHole = 0.5;
        tryVerify(() => !change.isWorking && change.problem !== "");
        verify(!change.canApply);
        change.longestHole = 0;
        tryVerify(() => change.canApply);
        change.apply();
        tryVerify(() => faults.isChecked && faults.count === 0);
        compare(faults.repairs, []);
    }

    function test_turns_faces_over() {
        const made = make();
        const [model, edit, change, faults, view] = [made.model, made.edit, made.change, made.faults, made.view];
        view.trigger("view.bottom");
        waitForRendering(view);
        mouseClick(view, 205, 190);
        compare(edit.summary, "1 triangle");
        view.trigger("mesh.turn_faces");
        tryVerify(() => change.canApply);
        change.apply();
        compare(model.undoName, "Turn Faces");
        tryVerify(() => faults.isChecked && faults.count === 2);
        compare(textOf(faults, 1), "Faces that face the wrong way: 1");
        faults.choose(1);
        compare(faults.currentText, "Place 1 of 1");
        compare(edit.summary, "1 triangle");
        compare(faults.repairs, ["mesh.turn_faces"]);

        // Finds it on its own.
        edit.unselectAll();
        view.trigger("mesh.turn_faces");
        tryVerify(() => change.canApply);
        compare(change.summary, "Triangles that are turned over: 1.");
        change.apply();
        tryVerify(() => faults.isChecked && faults.count === 1);
    }

    function test_resolves_crossings() {
        const made = make("crossing_boxes.stl");
        const [edit, change, faults, view] = [made.edit, made.change, made.faults, made.view];
        compare(faults.count, 1);
        verify(textOf(faults, 0).startsWith("Faces that cross each other"));
        compare(faults.repairs, ["mesh.resolve_crossings", "mesh.wrap"]);
        // Always in the whole part, whatever is selected.
        faults.choose(0);
        verify(edit.count > 0);
        view.trigger("mesh.resolve_crossings");
        verify(change.isRepair && change.ignoresSelection);
        tryVerify(() => change.canApply);
        compare(change.summary, "Shells that are cut, or joined with another: 1.");
        change.apply();
        tryVerify(() => faults.isChecked && faults.count === 0);
    }

    function test_wraps_a_part() {
        const made = make("crossing_boxes.stl");
        const [change, faults, view] = [made.change, made.faults, made.view];
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: change
        });
        // Coarse, so that it's quick.
        change.precision = 4;
        view.trigger("mesh.wrap");
        waitForPolish(testCase.Window.window);
        compare(findChild(bar, "meshChangeName").text, "Rebuild");
        compare(findChild(bar, "meshRepairPlace").text, "in the whole part");
        verify(findChild(bar, "meshPrecision").visible && findChild(bar, "meshWidestGap").visible);
        change.widestGap = 6;
        tryVerify(() => change.canApply, 20000);
        verify(change.summary.startsWith("Triangles of the new surface: "));
        verify(change.summary.endsWith(" away from the old one."));
        change.apply();
        tryVerify(() => faults.isChecked && faults.count === 0);
        // Not less than nothing.
        change.precision = -1;
        compare(change.precision, 0);
        change.widestGap = -1;
        compare(change.widestGap, 0);
        bar.destroy();
        wait(0);
    }

    function test_rebuilds_an_area() {
        const made = make();
        const [model, edit, change, faults, view] = [made.model, made.edit, made.change, made.faults, made.view];
        view.trigger("view.bottom");
        waitForRendering(view);
        mouseClick(view, 205, 190);
        compare(edit.summary, "1 triangle");
        change.precision = 1;
        view.trigger("mesh.wrap");
        verify(change.isRepair && !change.ignoresSelection);
        tryVerify(() => change.canApply, 20000);
        verify(change.summary.startsWith("Triangles of the new area: "));
        verify(change.summary.endsWith(" away from the old one."));
        change.apply();
        compare(model.undoName, "Rebuild Surface");
        tryVerify(() => edit.count > 1);
        // Too coarse for it, which changes nothing.
        model.undo();
        change.precision = 100;
        view.trigger("mesh.wrap");
        tryVerify(() => !change.isWorking && change.problem !== "", 20000);
        verify(change.problem.startsWith("The new surface doesn't fit"));
        verify(!change.canApply);
        change.reset();
        change.precision = 0;
    }

    function test_says_if_there_is_nothing_to_repair() {
        const made = make();
        const [edit, change, view] = [made.edit, made.change, made.view];
        for (const action of ["mesh.stitch", "mesh.turn_faces", "mesh.remove_faulty", "mesh.split_shared", "mesh.resolve_crossings"]) {
            view.trigger(action);
            verify(change.isRepair);
            tryVerify(() => !change.isWorking && change.problem !== "", 5000, action);
            verify(!change.canApply);
        }
        // Nothing of the large box is open.
        edit.selectAll();
        view.trigger("mesh.shells");
        edit.selectShells(MeshEditTool.Small, 5);
        edit.invert();
        view.trigger("mesh.fill_holes");
        tryVerify(() => !change.isWorking && change.problem.includes("selection"));
    }

    function test_the_panel_lists_and_repairs() {
        const made = make();
        const panel = createTemporaryObject(panelComponent, testCase, {
            tool: made.edit,
            document: made.model,
            faults: made.faults
        });
        panel.actionChosen.connect(action => made.view.trigger(action));
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: made.change
        });
        waitForPolish(testCase.Window.window);
        verify(!findChild(panel, "noMeshFaults").visible);
        const list = findChild(panel, "meshFaultList");
        compare(list.count, 1);
        mouseClick(list.itemAtIndex(0));
        compare(made.edit.summary, "3 edges");
        compare(findChild(panel, "faultPosition").text, "Hole 1 of 1");
        mouseClick(findChild(panel, "nextFault"));
        compare(findChild(panel, "faultPosition").text, "Hole 1 of 1");
        mouseClick(findChild(panel, "repair:mesh.fill_holes"));
        compare(made.change.mode, MeshChangeTool.FillHoles);
        compare(findChild(bar, "meshRepairPlace").text, "at the selection");
        verify(findChild(bar, "meshFilling").visible && !findChild(bar, "meshRemovesWalls").visible);
        tryVerify(() => made.change.canApply);
        compare(findChild(bar, "meshChangeText").text, "Holes that are filled: 1.");
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(bar, "meshChangeApply"));
        tryCompare(findChild(panel, "noMeshFaults"), "text", "None. The mesh is closed.");
        verify(!list.visible);

        const kinds = findChild(panel, "shellKind");
        kinds.currentIndex = MeshEditTool.Hidden;
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(panel, "selectShellsButton"));
        verify(made.edit.problem !== "");
        // Before their tools go.
        panel.destroy();
        bar.destroy();
        wait(0);
    }
}
