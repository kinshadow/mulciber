import QtQuick
import QtTest
import App

// Text as a solid, and on faces.
TestCase {
    id: testCase

    name: "Text"
    when: windowShown
    width: 900
    height: 700
    visible: true

    Component {
        id: modelComponent

        DocumentModel {}
    }

    Component {
        id: settingsComponent

        TextSettings {}
    }

    Component {
        id: toolComponent

        TextTool {}
    }

    Component {
        id: viewComponent

        Viewport {
            width: 400
            height: 300
            backgroundColor: "white"
            gridColor: "white"
            objectColor: "blue"
        }
    }

    Component {
        id: panelComponent

        TextPanel {
            x: 420
            width: 280
        }
    }

    function near(actual: double, expected: double, tolerance = 0.01) {
        verify(Math.abs(actual - expected) <= tolerance, `${actual} is not ${expected}`);
    }

    function make(): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const settings = createTemporaryObject(settingsComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model
        });
        return [model, view, settings];
    }

    function test_text_is_a_solid_that_can_be_changed() {
        const [model, view, settings] = make();
        verify(!settings.hasText);
        view.trigger("insert.text");
        verify(settings.hasText);
        compare(settings.text, "Text");
        // The capital letter is as high as it says. Round letters may be a little higher.
        settings.text = "H";
        near(model.selectionSize[1], 10, 0.05);
        near(model.selectionSize[2], settings.depth);
        settings.height = 20;
        near(model.selectionSize[1], 20, 0.1);
        settings.depth = 4;
        near(model.selectionSize[2], 4);
        const width = model.selectionSize[0];
        settings.isOtherWay = true;
        near(model.selectionSize[2], 20, 0.1);
        near(model.selectionSize[1], 4);
        near(model.selectionPosition[2], 0);
        settings.text = "HH";
        const two = model.selectionSize[0];
        verify(two > 2 * width);
        settings.letterGap = 50;
        near(model.selectionSize[0], two + 10, 0.05);
        settings.isBold = true;
        verify(settings.isBold);
        settings.isItalic = true;
        verify(settings.isItalic);
        // After scaling, the numbers are what is seen.
        model.scaleSelection(2, 2, 2);
        near(settings.height, 40, 0.01);
        near(settings.depth, 8);
        settings.height = 20;
        near(settings.height, 20);
    }

    function test_lines_move_when_they_are_aligned_but_not_the_text() {
        const [model, view, settings] = make();
        view.trigger("insert.text");
        settings.text = "HHHHH\nH";
        const [x, y] = model.selectionPosition;
        const width = model.selectionSize[0];
        settings.align = 0;
        near(model.selectionPosition[0], x);
        settings.align = 2;
        near(model.selectionPosition[0], x);
        near(model.selectionSize[0], width);
        const height = model.selectionSize[1];
        settings.lineDistance = 200;
        verify(model.selectionSize[1] > height + 5);
    }

    function test_typing_is_one_undo_step() {
        const [model, view, settings] = make();
        view.trigger("insert.text");
        for (const text of ["H", "He", "Hey"])
            settings.text = text;
        settings.endTyping();
        settings.text = "Hey you";
        settings.endTyping();
        compare(settings.text, "Hey you");
        model.undo();
        compare(settings.text, "Hey");
        model.undo();
        compare(settings.text, "Text");
        model.redo();
        compare(settings.text, "Hey");
        // After undo, typing doesn't change the step before.
        settings.text = "Ho";
        model.undo();
        compare(settings.text, "Hey");
    }

    function test_nothing_to_print_keeps_the_last_text() {
        const [model, view, settings] = make();
        view.trigger("insert.text");
        settings.text = " ";
        compare(settings.text, "Text");
        verify(settings.problem !== "");
        settings.text = "a b";
        compare(settings.problem, "");
        settings.text = "a\u{10fffd}b";
        verify(settings.problem.includes("\u{10fffd}"), settings.problem);
        compare(model.objectCount, 1);
    }

    function test_text_on_a_face_is_raised_or_cut() {
        const [model, view, settings] = make();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.textTool = tool;
        view.trigger("insert.box");
        const y = model.selectionPosition[1];
        view.trigger("view.front");
        view.trigger("insert.text_on_face");
        mouseClick(view, 200, 150);
        tryVerify(() => settings.hasText);
        verify(settings.isOnFace && !settings.isOtherWay && !tool.isActive);
        compare(model.objectCount, 1);
        verify(!model.hasHoles);
        settings.text = "H";
        // It stands on the front of the box, a little into it.
        near(model.selectionSize[2], 10, 0.05);
        near(model.selectionSize[1], 1.1);
        near(model.selectionPosition[1], y - 10 - 0.45);
        settings.isOtherWay = true;
        verify(model.hasHoles);
        near(model.selectionPosition[1], y - 10 + 0.45);
        settings.isOtherWay = false;
        verify(!model.hasHoles);
        // The next one is like it.
        model.selectAll();
        view.trigger("insert.text");
        verify(!settings.isOnFace);
    }

    function test_without_its_font_text_keeps_its_letters() {
        const [other, otherView, otherSettings] = make();
        otherView.trigger("insert.text");
        const usual = otherSettings.font;
        const [model, view, settings] = make();
        model.open(Qt.resolvedUrl("../data/missing_font.3mf"));
        tryVerify(() => model.objectCount === 1);
        model.selectAll();
        verify(settings.hasText && settings.isFontMissing);
        compare(settings.text, "I");
        settings.height = 20;
        near(model.selectionSize[1], 20);
        near(model.selectionSize[0], 4);
        settings.text = "O";
        settings.isBold = true;
        compare(settings.text, "I");
        verify(!settings.isBold);
        settings.font = usual;
        verify(!settings.isFontMissing);
        settings.text = "O";
        compare(settings.text, "O");
    }

    function test_clicks_that_find_no_flat_face_say_so() {
        const [model, view] = make();
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        view.textTool = tool;
        view.trigger("insert.sphere");
        view.trigger("view.front");
        view.trigger("insert.text_on_face");
        mouseClick(view, 200, 150);
        tryVerify(() => tool.problem.includes("flat"));
        verify(tool.isActive);
    }

    function test_letters_from_other_writings_are_solids() {
        const [model, view, settings] = make();
        view.trigger("insert.text");
        for (const text of ["äß", "Жя", "שלום", "مرحبا", "fi ffi", "8%&@"]) {
            settings.text = text;
            // Which fonts there are depends on the computer.
            if (settings.problem === "")
                compare(settings.text, text);
            verify(model.selectionSize[0] > 1);
        }
    }

    function test_the_panel_follows_the_text() {
        const [model, view] = make();
        const panel = createTemporaryObject(panelComponent, testCase, {
            document: model
        });
        const field = findChild(panel, "textField");
        verify(!panel.hasText);
        view.trigger("insert.text");
        verify(panel.hasText);
        waitForItemPolished(panel);
        panel.edit();
        keyClick(Qt.Key_H);
        keyClick(Qt.Key_Return);
        keyClick(Qt.Key_I);
        compare(field.text, "h\ni");
        // Without anything to print, the field may be empty until the keyboard goes elsewhere.
        field.clear();
        verify(findChild(panel, "textProblem").visible);
        compare(field.text, "");
        const height = findChild(panel, "textHeight");
        mouseClick(height);
        compare(field.text, "h\ni");
        height.selectAll();
        keyClick(Qt.Key_5);
        keyClick(Qt.Key_Return);
        near(model.selectionSize[2], 3);
        model.undo();
        model.undo();
        compare(field.text, "Text");
        mouseClick(findChild(panel, "textBold"));
        compare(model.undoName, "Change Text");
    }
}
