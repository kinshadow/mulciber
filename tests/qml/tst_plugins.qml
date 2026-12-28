import QtQuick
import QtTest
import App

TestCase {
    id: testCase

    name: "Plugins"
    when: windowShown

    Component {
        id: mainComponent

        Main {}
    }

    readonly property string pluginId: "io.github.example.bad"

    // Nothing is saved, and only the included plugins are there.
    function cleanup() {
        Plugins.refuse();
        Plugins.remove(pluginId);
        testFiles.openProfile(testFiles.url("missing/profile.xml"));
        UserSettings.useDefaults();
        compare(Plugins.items.length, 6);
    }

    function manifest(version: string): string {
        return JSON.stringify({
            id: pluginId,
            name: "Bad <b>one</b>",
            version: version,
            author: "Somebody",
            license: "MIT",
            interface: testFiles.pluginInterface(),
            kind: "native",
            provides: ["importer"],
            entry: "bad",
            formats: [
                {
                    name: "Bad",
                    extensions: ["bad", "stl"]
                }
            ]
        });
    }

    function writePlugin(version: string): url {
        const file = testFiles.url("bad.mulciberplugin");
        testFiles.writePlugin(file, manifest(version));
        return file;
    }

    function installed(): var {
        return Plugins.items.find(item => item.id === pluginId);
    }

    // As a user who has read the question.
    function install(window: var) {
        const dialog = findChild(window, "pluginDialog");
        Plugins.lookAt(writePlugin("1.0"));
        tryCompare(dialog, "opened", true);
        dialog.accept();
        tryCompare(dialog, "visible", false);
        verify(installed());
    }

    // The list may be longer than the page, by how much depends on the system's font.
    function scrollTo(item: Item) {
        waitForItemPolished(item);
        let list = item.parent;
        while (!(list instanceof Flickable))
            list = list.parent;
        const y = item.mapToItem(list.contentItem, 0, 0).y;
        list.contentY = Math.max(0, Math.min(y, list.contentHeight - list.height));
    }

    function test_a_dropped_plugin_is_installed_only_after_a_warning() {
        const window = createTemporaryObject(mainComponent, testCase);
        const dialog = findChild(window, "pluginDialog");
        const area = findChild(window, "dropArea");
        const model = (findChild(window, "viewport") as Viewport).document;
        const file = writePlugin("1.0");
        area.offer([file]);
        compare(area.description, "Install the plugin “bad.mulciberplugin”");
        verify(area.finish([file]));
        tryCompare(dialog, "opened", true);
        compare(dialog.title, "Install this plugin?");
        verify(findChild(window, "pluginWarning").visible);
        compare(Plugins.offered.name, "Bad <b>one</b>");
        compare(Plugins.offered.author, "Somebody");
        verify(!installed());
        verify(!model.canOpen("file:///a.bad"));
        mouseClick(findChild(window, "refusePluginButton"));
        tryCompare(dialog, "visible", false);
        verify(!installed());

        area.finish([file]);
        tryCompare(dialog, "opened", true);
        mouseClick(findChild(window, "confirmPluginButton"));
        tryCompare(dialog, "visible", false);
        compare(installed().version, "1.0");
        verify(installed().isEnabled);
        verify(model.canOpen("file:///a.bad"));
        verify(model.nameFilters.includes("Bad files (*.bad *.stl)"));

        // A newer version.
        area.finish([writePlugin("1.1")]);
        tryCompare(dialog, "opened", true);
        compare(dialog.title, "Replace version 1.0 of this plugin?");
        dialog.accept();
        compare(installed().version, "1.1");
    }

    function test_plugins_can_be_turned_off_and_removed() {
        const file = testFiles.url("plugins.xml");
        testFiles.openProfile(file);
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        install(window);
        findChild(window, "settingsDialog").openPlugins();
        const dialog = findChild(window, "settingsDialog");
        tryCompare(dialog, "opened", true);
        const included = findChild(findChild(window, "pluginsPage"), "plugin io.github.kinshadow.stl");
        verify(!findChild(included, "removeButton").visible);

        const box = findChild(findChild(findChild(window, "pluginsPage"), "plugin " + pluginId), "enabledBox");
        scrollTo(box);
        mouseClick(box);
        verify(!installed().isEnabled);
        verify(!model.canOpen("file:///a.bad"));
        tryVerify(() => String(testFiles.read(file)).includes(`<plugin id="${pluginId}" enabled="false" />`));

        const row = findChild(findChild(window, "pluginsPage"), "plugin " + pluginId);
        const button = findChild(row, "removeButton");
        scrollTo(button);
        mouseClick(button);
        const question = findChild(window, "pluginDialog");
        tryCompare(question, "opened", true);
        verify(question.title.startsWith("Remove “Bad"));
        verify(installed());
        mouseClick(findChild(window, "confirmPluginButton"));
        tryCompare(question, "visible", false);
        verify(!installed());
        tryVerify(() => !String(testFiles.read(file)).includes(pluginId));
    }

    function test_the_user_chooses_between_plugins_for_a_format() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        compare(Plugins.contests.length, 0);
        install(window);
        const dialog = findChild(window, "settingsDialog");
        dialog.openPlugins();
        tryCompare(dialog, "opened", true);
        compare(findChild(findChild(window, "pluginsPage"), "open stl").currentText, "STL");
        const box = findChild(findChild(window, "pluginsPage"), "open stl");
        box.currentIndex = 1;
        box.activated(1);
        compare(Plugins.contests[0].ids[0], pluginId);
        tryVerify(() => findChild(findChild(window, "pluginsPage"), "open stl").currentText.startsWith("Bad"));

        const file = testFiles.url("really.stl");
        testFiles.write(file, "bad nothing");
        model.open(file);
        tryCompare(model, "objectCount", 1);
    }

    function test_a_plugin_that_keeps_crashing_is_turned_off() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        const message = findChild(window, "messageDialog");
        install(window);
        testFiles.write(testFiles.url("good.bad"), "bad nothing");
        testFiles.write(testFiles.url("crash.bad"), "bad crash");
        function crash() {
            model.open(testFiles.url("crash.bad"));
            tryCompare(message, "opened", true);
            verify(message.message.includes("crash"));
            message.close();
            tryCompare(message, "visible", false);
        }
        crash();
        crash();
        // It works in between.
        model.open(testFiles.url("good.bad"));
        tryCompare(model, "objectCount", 1);
        crash();
        crash();
        verify(installed().isEnabled);
        model.open(testFiles.url("crash.bad"));
        tryVerify(() => !installed().isEnabled);
        tryVerify(() => message.message.includes("three times in a row"));
    }

    function test_files_that_are_not_plugins_give_a_message() {
        const window = createTemporaryObject(mainComponent, testCase);
        const message = findChild(window, "messageDialog");
        const file = testFiles.url("text.mulciberplugin");
        testFiles.write(file, "Hello");
        Plugins.lookAt(file);
        tryCompare(message, "opened", true);
        compare(message.message, "“text.mulciberplugin” isn't a plugin, or it is damaged.");
        verify(!findChild(window, "pluginDialog").visible);
    }
}
