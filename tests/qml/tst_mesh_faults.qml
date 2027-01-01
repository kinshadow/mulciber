import QtQuick
import QtQuick.Controls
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
        id: shellsComponent

        MeshShellModel {}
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
        id: spyComponent

        SignalSpy {}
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
    function make(file = "two_shells.stl") {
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
        model.open(file.toString().includes("/") ? file : Qt.resolvedUrl("../data/" + file));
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

    function test_thickens_what_is_open() {
        const made = make();
        const [model, edit, change, faults, view] = [made.model, made.edit, made.change, made.faults, made.view];
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: change
        });
        faults.choose(0);
        compare(faults.repairs, ["mesh.fill_holes", "mesh.stitch", "mesh.thicken"]);
        edit.unselectAll();
        change.thickness = 0.5;
        view.trigger("mesh.thicken");
        waitForPolish(testCase.Window.window);
        verify(change.isRepair && !change.ignoresSelection);
        compare(findChild(bar, "meshChangeName").text, "Thicken");
        compare(findChild(bar, "meshRepairPlace").text, "in the whole part");
        for (const name of ["meshThickness", "meshThickenWay", "meshOtherSide", "meshMayCut"])
            verify(findChild(bar, name).visible, name);
        verify(!findChild(bar, "meshPrecision").visible);
        tryVerify(() => change.canApply, 20000);
        compare(change.summary, "Surfaces that become solid: 1.");

        // The other side is as good here, as there is nothing around it.
        mouseClick(findChild(bar, "meshOtherSide"));
        verify(change.otherSide && !change.canApply);
        tryVerify(() => change.canApply, 20000);

        // Along X, the sides that run along it can't get thicker.
        const way = findChild(bar, "meshThickenWay") as ComboBox;
        way.activated(1);
        compare(change.way, MeshChangeTool.X);
        compare(way.currentIndex, 1);
        tryVerify(() => !change.isWorking && change.problem !== "", 20000);
        verify(change.problem.startsWith("This doesn't fit at the marked places, or"));
        // The view can go there.
        const show = findChild(bar, "meshChangeShow");
        verify(change.hasProblemPlace && show.visible);
        const shown = createTemporaryObject(spyComponent, testCase, {
            target: bar,
            signalName: "problemShown"
        });
        waitForPolish(testCase.Window.window);
        mouseClick(show);
        compare(shown.count, 1);
        waitForRendering(view);
        const before = grabImage(testCase);
        view.zoomToMeshProblem();
        tryVerify(() => !grabImage(testCase).equals(before));
        verify(!change.canApply);
        // A direction needs a length.
        way.activated(5);
        compare(change.way, MeshChangeTool.Free);

        way.activated(0);
        tryVerify(() => change.canApply, 20000);
        verify(!change.hasProblemPlace && !show.visible);
        change.apply();
        compare(model.undoName, "Thicken Surface");
        tryVerify(() => faults.isChecked && faults.count === 0);

        // Now there is nothing open.
        edit.unselectAll();
        view.trigger("mesh.thicken");
        tryVerify(() => !change.isWorking && change.problem !== "", 20000);
        verify(change.problem.includes("closed already"));
        // Not less than nothing.
        change.thickness = -1;
        compare(change.thickness, 0.01);
        change.thickness = 2;
        bar.destroy();
        wait(0);
    }

    // Each selection has its own hollow side. Choosing any direction starts with that.
    function test_the_direction_to_the_hollow_side_belongs_to_the_selection() {
        const sheet = corners => "facet normal 0 0 0\nouter loop\n" + corners.map(c => "vertex " + c + "\n").join("") + "endloop\nendfacet\n";
        const file = testFiles.url("sheets.stl");
        testFiles.write(file, "solid s\n" + sheet(["0 0 0", "10 0 0", "0 10 0"]) + sheet(["50 0 0", "50 20 0", "50 0 20"]) + "endsolid s\n");
        const made = make(file);
        const [edit, change, view] = [made.edit, made.change, made.view];
        const list = createTemporaryObject(shellsComponent, testCase, {
            tool: edit
        });
        tryCompare(list, "count", 2);
        const direction = () => {
            tryVerify(() => change.canApply, 20000);
            change.way = MeshChangeTool.Free;
            const found = [change.directionX, change.directionY, change.directionZ].map(Math.round);
            change.way = MeshChangeTool.Normal;
            return found.map(Math.abs).join(" ");
        };
        list.activate(0, "select.click");
        view.trigger("mesh.thicken");
        const first = direction();
        // While the tool is open.
        list.activate(1, "select.click");
        const second = direction();
        compare([first, second].sort(), ["0 0 1", "1 0 0"]);
    }

    function test_selects_all_faults_of_a_kind() {
        const made = make();
        const [edit, faults, view] = [made.edit, made.faults, made.view];
        verify(!faults.canChooseAll);
        view.trigger("mesh.all_faults");
        compare(faults.currentText, "Hole 1 of 1");
        compare(edit.summary, "3 edges");
        makeSecondHole(made);
        const panel = createTemporaryObject(panelComponent, testCase, {
            tool: edit,
            document: made.model,
            faults: faults
        });
        panel.actionChosen.connect(action => view.trigger(action));
        waitForPolish(testCase.Window.window);
        const button = findChild(panel, "allFaults");
        verify(button.visible);
        mouseClick(button);
        compare(faults.currentText, "All 2");
        compare(edit.summary, "6 edges");
        // From there, it goes on with single ones.
        view.trigger("mesh.next_fault");
        compare(faults.currentText, "Hole 1 of 2");
        compare(edit.summary, "3 edges");
        view.trigger("mesh.all_faults");
        view.trigger("mesh.previous_fault");
        compare(faults.currentText, "Hole 2 of 2");
        view.trigger("mesh.all_faults");
        faults.choose(0);
        compare(faults.currentText, "Hole 1 of 2");

        view.trigger("mesh.all_faults");
        view.trigger("mesh.fill_holes");
        tryVerify(() => made.change.canApply);
        made.change.apply();
        tryVerify(() => faults.isChecked && faults.count === 0);
        panel.destroy();
        wait(0);
    }

    function test_the_panel_finds_triangles_and_keeps_names() {
        const made = make("two_shells.stl");
        const edit = made.edit;
        const panel = createTemporaryObject(panelComponent, testCase, {
            tool: edit,
            document: made.model,
            faults: made.faults
        });
        const save = createTemporaryObject(spyComponent, testCase, {
            target: panel,
            signalName: "actionChosen"
        });
        const button = findChild(panel, "saveSelection");
        const list = findChild(panel, "savedList");
        verify(!button.enabled && !list.visible);
        const kinds = findChild(panel, "shellKind");
        // The small box has sides of 2 mm.
        kinds.currentIndex = 4;
        const field = findChild(panel, "shellLimit");
        field.limit = 3;
        waitForPolish(testCase.Window.window);
        verify(field.visible);
        mouseClick(findChild(panel, "selectShellsButton"));
        compare(edit.summary, "11 triangles");
        kinds.currentIndex = 5;
        waitForPolish(testCase.Window.window);
        mouseClick(findChild(panel, "selectShellsButton"));
        compare(edit.summary, "12 triangles");
        waitForPolish(testCase.Window.window);
        mouseClick(button);
        compare(save.count, 1);
        compare(save.signalArguments[0][0], "mesh.save_selection");
        edit.saveSelection("Large");
        edit.unselectAll();
        tryCompare(list, "count", 1);
        verify(list.visible);
        waitForPolish(testCase.Window.window);
        mouseClick(list.itemAtIndex(0), 20, 10);
        compare(edit.summary, "12 triangles");
        mouseClick(findChild(list.itemAtIndex(0), "removeSaved0"));
        tryCompare(list, "count", 0);
        compare(edit.summary, "12 triangles");
        panel.destroy();
        wait(0);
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
