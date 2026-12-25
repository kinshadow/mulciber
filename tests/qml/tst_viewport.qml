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
        compare(Controls.shortcuts("view.right"), ["2"]);
    }
}
