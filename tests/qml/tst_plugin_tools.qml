import QtQuick
import QtQuick.Controls
import QtTest
import App

// The tools that plugins bring.
TestCase {
    id: testCase

    name: "PluginTools"
    when: windowShown

    readonly property string pluginId: "io.github.example.bad"
    readonly property string told: `plugin:${pluginId}:told`
    readonly property string add: `plugin:${pluginId}:add`

    Component {
        id: mainComponent

        Main {}
    }

    Component {
        id: controlsComponent

        ControlsModel {}
    }

    function cleanup() {
        Plugins.refuse();
        Plugins.remove(pluginId);
        testFiles.openProfile(testFiles.url("missing/profile.xml"));
        UserSettings.useDefaults();
    }

    function install() {
        const file = testFiles.url("tools.mulciberplugin");
        testFiles.writePlugin(file, JSON.stringify({
            id: pluginId,
            name: "Bad",
            version: "1.0",
            interface: testFiles.pluginInterface(),
            kind: "native",
            provides: ["tool"],
            entry: "bad",
            tools: [
                {
                    id: "told",
                    name: "Do & <b>paint</b>",
                    about: "Paints everything.",
                    settings: [
                        {
                            id: "size",
                            name: "Size",
                            kind: "number",
                            "default": 25.4,
                            maximum: 100,
                            unit: "mm"
                        },
                        {
                            id: "removes",
                            name: "Remove",
                            about: "Takes it away.",
                            kind: "switch"
                        },
                        {
                            id: "word",
                            name: "Word",
                            kind: "text",
                            "default": "Hi"
                        },
                        {
                            id: "side",
                            name: "Side",
                            kind: "choice",
                            choices: [
                                {
                                    id: "left",
                                    name: "To the left"
                                },
                                {
                                    id: "right",
                                    name: "To the right"
                                }
                            ]
                        },
                        {
                            id: "shade",
                            name: "Shade",
                            kind: "color",
                            "default": "#ff8000"
                        },
                        {
                            id: "filament",
                            name: "Filament",
                            kind: "filament"
                        }
                    ]
                },
                {
                    id: "add",
                    name: "Add something",
                    needs_selection: false
                },
                {
                    id: "crash",
                    name: "Crash"
                },
                {
                    id: "wait",
                    name: "Wait"
                }
            ]
        }));
        Plugins.lookAt(file);
        tryVerify(() => Plugins.offered.id === pluginId);
        Plugins.install();
        compare(Plugins.tools.length, 4);
    }

    function make(): var {
        install();
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        return [window, view, findChild(window, "pluginTool") as PluginTool, findChild(window, "pluginToolBar")];
    }

    function typeInto(field: TextField, text: string) {
        waitForPolish(field.Window.window);
        mouseClick(field);
        tryCompare(field, "activeFocus", true);
        field.selectAll();
        for (const character of text)
            keyClick(character);
        keyClick(Qt.Key_Return);
    }

    function test_a_tool_shows_its_result_and_applies_it_as_one_step() {
        const [window, view, tool, bar] = make();
        const model = view.document;
        view.trigger("insert.box");
        view.trigger(told);
        verify(tool.isActive);
        verify(bar.visible);
        compare((findChild(bar, "pluginToolTitle") as Label).text, "Do & <b>paint</b>");
        tryCompare(tool, "canApply", true);
        compare(tool.problem, "");
        compare(tool.summary, "Changed objects: 1.");
        compare(tool.warnings, "Hi 25.40");
        compare(model.undoName, "Add Box");
        verify(waitForPolish(window));
        mouseClick(findChild(bar, "pluginToolApply"));
        verify(!tool.isActive);
        verify(!bar.visible);
        compare(model.undoName, "Do & <b>paint</b>");
        compare(model.selectedCount, 1);
        model.undo();
        compare(model.undoName, "Add Box");
    }

    function test_settings_change_the_result_and_stay() {
        const [window, view, tool, bar] = make();
        view.trigger("insert.box");
        view.trigger(told);
        window.requestActivate();
        tryCompare(window, "active", true);
        UserSettings.units = 1;
        const size = findChild(bar, "value:size") as NumberField;
        compare(Number.fromLocaleString(Qt.locale(), size.text), 1);
        typeInto(size, "2");
        fuzzyCompare(tool.values.size, 50.8, 1e-9);
        typeInto(size, "99");
        compare(tool.values.size, 100);
        typeInto(findChild(bar, "value:word") as TextField, "abc");
        tryCompare(tool, "warnings", "abc 100.00");

        const side = findChild(bar, "value:side") as ComboBox;
        compare(side.currentText, "To the left");
        side.activated(1);
        compare(tool.values.side, "right");
        compare(side.currentText, "To the right");
        verify(Qt.colorEqual((findChild(bar, "value:shade") as ColorSwatch).color, "#ff8000"));
        tool.setValue("shade", Qt.color("blue"));
        compare(tool.values.shade, "#0000ff");
        compare(tool.values.filament, tool.filaments.length > 0 ? 1 : 0);

        compare((findChild(bar, "value:removes") as TickBox).tip, "Takes it away.");
        mouseClick(findChild(bar, "value:removes"));
        compare(tool.values.removes, true);
        tryCompare(tool, "summary", "Removed objects: 1.");

        // The next time everything is as it was.
        view.trigger("select.clear");
        verify(!tool.isActive);
        view.trigger(told);
        compare(tool.values.size, 100);
        compare(tool.values.removes, true);
        view.trigger(told);
        verify(!tool.isActive);
    }

    function test_problems_are_shown_and_nothing_changes() {
        const [window, view, tool, bar] = make();
        const model = view.document;
        view.trigger(told);
        compare(tool.problem, "Select one or more objects.");
        view.trigger("insert.box");
        tryCompare(tool, "canApply", true);
        view.trigger(`plugin:${pluginId}:crash`);
        verify(tool.isActive);
        tryCompare(tool, "problem", "The plugin “Bad” stopped. Nothing was changed.");
        verify(!tool.canApply);
        compare(model.undoName, "Add Box");

        view.trigger(`plugin:${pluginId}:wait`);
        verify(tool.isWorking);
        compare((findChild(bar, "pluginToolText") as Label).text, "Working…");
        verify(waitForPolish(window));
        mouseClick(findChild(bar, "pluginToolCancel"));
        verify(!tool.isActive);
        verify(!tool.isWorking);
    }

    function test_new_objects_need_no_selection_and_are_selected() {
        const [, view, tool] = make();
        const model = view.document;
        view.trigger(add);
        tryCompare(tool, "canApply", true);
        compare(tool.summary, "New objects: 1.");
        tool.apply();
        compare(model.objectCount, 1);
        compare(model.selectedCount, 1);
    }

    function test_other_tools_end_it() {
        const [, view, tool] = make();
        view.trigger("insert.box");
        view.trigger(told);
        verify(tool.isActive);
        view.trigger("view.measure");
        verify(!tool.isActive);
        view.trigger(told);
        verify(tool.isActive);
        Plugins.setEnabled(pluginId, false);
        verify(!tool.isActive);
        compare(Plugins.tools.length, 0);
    }

    function test_menus_and_the_toolbar_have_them() {
        const [window, view, tool] = make();
        const button = findChild(findChild(window, "mainToolBar").contentItem, "tool:plugin_tools") as IconButton;
        verify(button.visible || findChild(window, "mainToolBar").currentTab !== 3);
        for (const name of ["pluginToolMenu", "toolPluginMenu"]) {
            const menu = findChild(window, name) as PluginMenu;
            compare(menu.count, 4);
            const item = menu.itemAt(0) as ActionItem;
            compare(item.text, "Do && <b>paint</b>…");
            compare(item.enabled, false);
            compare(menu.itemAt(1).enabled, true);
        }
        view.trigger("insert.box");
        const first = (findChild(window, "toolPluginMenu") as PluginMenu).itemAt(0) as ActionItem;
        compare(first.enabled, true);
        first.action ? first.action.trigger() : first.triggered();
        verify(tool.isActive);
        findChild(window, "mainToolBar").currentTab = 3;
        verify(button.visible);
        verify(button.isOn);
        Plugins.setEnabled(pluginId, false);
        compare((findChild(window, "pluginToolMenu") as PluginMenu).count, 0);
        verify(!button.visible);
    }

    function test_the_user_can_give_them_keys() {
        const [window, view, tool] = make();
        const table = createTemporaryObject(controlsComponent, testCase, {
            search: "paint tools of plugins"
        });
        compare(table.count, 1);
        compare(table.nameOf(told), "Do & <b>paint</b>");
        verify(!table.hasChanges);
        table.add(told, "Ctrl+J");
        verify(table.hasChanges);
        compare(Controls.inputTexts[told], table.textOf("Ctrl+J"));
        compare(table.ownerOf("Ctrl+J"), told);

        view.trigger("insert.box");
        window.requestActivate();
        tryCompare(window, "active", true);
        view.forceActiveFocus();
        keyClick(Qt.Key_J, Qt.ControlModifier);
        verify(tool.isActive);

        // Turned off, it keeps its key, and removed it doesn't.
        Plugins.setEnabled(pluginId, false);
        compare(table.count, 0);
        compare(table.ownerOf("Ctrl+J"), told);
        Plugins.remove(pluginId);
        compare(table.ownerOf("Ctrl+J"), "");
        verify(!table.hasChanges);
    }

    function test_their_keys_can_be_reset() {
        install();
        const table = createTemporaryObject(controlsComponent, testCase);
        table.add(told, "Ctrl+J");
        table.reset(told);
        compare(table.ownerOf("Ctrl+J"), "");
        table.add(told, "Ctrl+J");
        table.resetAll();
        compare(table.ownerOf("Ctrl+J"), "");
    }

    function test_the_example_in_python_drills_holes() {
        if (!testFiles.hasPythonSolids())
            skip("this build has no geometry for Python");
        const id = "io.github.kinshadow.example.hole-grid";
        const file = testFiles.url("example.mulciberplugin");
        testFiles.writeExample(file, "hole_grid");
        Plugins.lookAt(file);
        tryVerify(() => Plugins.offered.id === id);
        Plugins.install();
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const tool = findChild(window, "pluginTool") as PluginTool;
        view.trigger("insert.box");
        view.trigger(`plugin:${id}:drill_grid`);
        tryCompare(tool, "canApply", true, 20000);
        compare(tool.summary, "Changed objects: 1.");
        tool.setValue("width", 400);
        tryVerify(() => tool.warnings.endsWith("is too small for a hole."), 20000);
        verify(!tool.canApply);
        tool.isActive = false;
        Plugins.remove(id);
    }

    function test_the_list_of_plugins_says_what_they_bring() {
        install();
        const item = Plugins.items.find(other => other.id === pluginId);
        compare(item.abilities, "Tools: Do & <b>paint</b>, Add something, Crash, Wait");
    }
}
