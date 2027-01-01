import QtQuick
import QtQuick.Controls
import QtTest
import App

// Objects whose open surfaces get a thickness.
TestCase {
    id: testCase

    name: "Thicken"
    when: windowShown
    width: 900
    height: 500
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: toolComponent

        ThickenTool {}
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

        ThickenBar {
            y: 310
        }
    }

    // A tray: a box of 20 mm without a top.
    function make(): var {
        const corners = [[0, 0, 0], [20, 0, 0], [20, 20, 0], [0, 20, 0], [0, 0, 20], [20, 0, 20], [20, 20, 20], [0, 20, 20]];
        const faces = [[0, 2, 1], [0, 3, 2], [0, 1, 5], [0, 5, 4], [1, 2, 6], [1, 6, 5], [2, 3, 7], [2, 7, 6], [3, 0, 4], [3, 4, 7]];
        const file = testFiles.url("tray.stl");
        testFiles.write(file, "solid s\n" + faces.map(face => "facet normal 0 0 0\nouter loop\n" + face.map(i => "vertex " + corners[i].join(" ") + "\n").join("") + "endloop\nendfacet\n").join("") + "endsolid s\n");
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            thickenTool: tool
        });
        model.open(file);
        tryCompare(model, "objectCount", 1);
        model.selectAll();
        view.trigger("edit.thicken");
        verify(tool.isActive);
        return [model, view, tool];
    }

    function test_shows_the_result_and_applies_it_as_one_step() {
        const [model, view, tool] = make();
        verify(!tool.canApply && tool.isWorking);
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        compare(tool.summary, "Surfaces that become solid: 1.");
        verify(!tool.hasMarkedPlace);
        tool.otherSide = true;
        tool.thickness = 3;
        verify(!tool.canApply);
        tryVerify(() => tool.canApply);
        tool.apply();
        verify(!tool.isActive);
        compare(model.undoName, "Thicken");
        compare(Math.round(model.selectionSize[0]), 26);
        // The thickness is for the next objects too, but not the side.
        view.trigger("edit.thicken");
        compare(tool.thickness, 3);
        verify(!tool.otherSide);
        tryVerify(() => tool.summary.includes("closed already"));
        verify(!tool.canApply);
        tool.thickness = -1;
        compare(tool.thickness, 0.01);
    }

    // More than there is room for: the new sides would meet in the middle.
    function test_marks_places_with_too_little_room() {
        const [, view, tool] = make();
        tool.thickness = 30;
        tryVerify(() => !tool.isWorking);
        verify(tool.hasMarkedPlace, tool.summary);
        verify(tool.summary.includes("marked"), tool.summary);
        waitForRendering(view);
        const before = grabImage(testCase);
        view.zoomToThickenPlaces();
        tryVerify(() => !grabImage(testCase).equals(before));
    }

    function test_the_bar() {
        const [, , tool] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const text = findChild(bar, "thickenText") as Label;
        const apply = findChild(bar, "thickenApply");
        const thickness = findChild(bar, "thickenThickness");
        testCase.Window.window.requestActivate();
        tryCompare(testCase.Window.window, "active", true);
        verify(!bar.hasKeyboard);
        thickness.forceActiveFocus();
        verify(bar.hasKeyboard);
        thickness.selectAll();
        keyClick(Qt.Key_4);
        keyClick(Qt.Key_Return);
        compare(tool.thickness, 4);
        for (const [name, property] of [["thickenOtherSide", "otherSide"], ["thickenMayCut", "mayCut"]]) {
            waitForPolish(testCase.Window.window);
            mouseClick(findChild(bar, name));
            verify(tool[property], name);
        }
        tryVerify(() => apply.enabled);
        compare(text.text, tool.summary);
        verify(!findChild(bar, "thickenShow").visible);
        waitForItemPolished(bar);
        verify(bar.width <= testCase.width, `${bar.width} is too wide`);
        mouseClick(apply);
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
