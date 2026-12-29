import QtQuick
import QtQuick.Controls
import QtTest
import App

// Objects of fewer triangles.
TestCase {
    id: testCase

    name: "Simplify"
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

        SimplifyTool {}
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

        SimplifyBar {
            y: 310
        }
    }

    function make(): var {
        const model = createTemporaryObject(modelComponent, testCase);
        const tool = createTemporaryObject(toolComponent, testCase, {
            document: model
        });
        const view = createTemporaryObject(viewComponent, testCase, {
            document: model,
            simplifyTool: tool
        });
        view.trigger("insert.sphere");
        view.trigger("edit.simplify");
        verify(tool.isActive);
        return [model, view, tool];
    }

    // The numbers of triangles before and after.
    function counts(tool: SimplifyTool): var {
        const [, before, after] = tool.summary.match(/From (\S+) to (\S+) triangles/);
        return [before, after].map(text => Number.fromLocaleString(Qt.locale(), text));
    }

    function test_shows_the_result_and_applies_it_as_one_step() {
        const [model, view, tool] = make();
        verify(!tool.canApply && tool.isWorking);
        tool.change = 0.2;
        tryVerify(() => tool.canApply);
        compare(tool.problem, "");
        const [before, after] = counts(tool);
        verify(after < before / 2, tool.summary);
        compare(model.undoName, "Add Sphere");
        tool.apply();
        verify(!tool.isActive);
        compare(model.undoName, "Simplify");
        compare(model.selectedCount, 1);
        view.trigger("edit.simplify");
        tryVerify(() => !tool.isWorking);
        verify(tool.summary.includes(after.toLocaleString(Qt.locale(), "f", 0)), tool.summary);
        tool.isActive = false;
        model.undo();
        compare(model.undoName, "Add Sphere");
    }

    function test_ends_at_a_number_of_triangles() {
        const [, , tool] = make();
        tool.byCount = true;
        tryVerify(() => tool.canApply);
        const [before, half] = counts(tool);
        // Half of them, until another number is chosen.
        compare(tool.count, Math.floor(before / 2));
        verify(half <= tool.count && half >= tool.count - 2, tool.summary);
        tool.count = 200;
        verify(!tool.canApply);
        tryVerify(() => tool.canApply);
        compare(counts(tool)[1], 200);
        tool.count = before + 10;
        tryVerify(() => tool.summary !== "");
        verify(!tool.canApply);
        tool.byCount = false;
        tryVerify(() => tool.canApply);
    }

    function test_follows_the_selection() {
        const [model, view, tool] = make();
        tool.change = 0.2;
        tryVerify(() => tool.canApply);
        const [one] = counts(tool);
        view.trigger("insert.sphere");
        model.selectAll();
        tryVerify(() => tool.canApply);
        compare(counts(tool)[0], 2 * one);
        model.clearSelection();
        verify(tool.problem !== "" && !tool.canApply && !tool.isWorking);
        view.trigger("insert.box");
        tryVerify(() => tool.summary !== "");
        compare(tool.problem, "");
        verify(!tool.canApply);
        view.trigger("select.clear");
        verify(!tool.isActive);
    }

    function test_the_bar() {
        const [, , tool] = make();
        const bar = createTemporaryObject(barComponent, testCase, {
            tool: tool
        });
        const text = findChild(bar, "simplifyText") as Label;
        const apply = findChild(bar, "simplifyApply");
        const change = findChild(bar, "simplifyChange") as TextField;
        const count = findChild(bar, "simplifyCount") as TextField;
        verify(change.visible && !count.visible);
        testCase.Window.window.requestActivate();
        tryCompare(testCase.Window.window, "active", true);
        change.forceActiveFocus();
        verify(bar.hasKeyboard);
        change.selectAll();
        keyClick(Qt.Key_1);
        keyClick(Qt.Key_Return);
        compare(tool.change, 1);
        tryVerify(() => apply.enabled);
        compare(text.text, tool.summary);
        waitForItemPolished(bar);
        mouseClick(findChild(bar, "simplifyByCount"));
        verify(tool.byCount && count.visible && !change.visible);
        waitForItemPolished(bar);
        verify(bar.width <= testCase.width, `${bar.width} is too wide`);
        count.forceActiveFocus();
        count.selectAll();
        for (const key of [Qt.Key_1, Qt.Key_0, Qt.Key_0])
            keyClick(key);
        keyClick(Qt.Key_Return);
        compare(tool.count, 100);
        tryVerify(() => apply.enabled);
        waitForItemPolished(bar);
        mouseClick(apply);
        verify(!tool.isActive);
        bar.destroy();
        wait(0);
    }
}
