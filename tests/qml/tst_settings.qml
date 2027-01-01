import QtQuick
import QtTest
import App

TestCase {
    id: testCase

    name: "Settings"
    when: windowShown

    Component {
        id: mainComponent

        Main {}
    }

    // Nothing is saved, and everything has its default.
    function cleanup() {
        testFiles.openProfile(testFiles.url("missing/profile.xml"));
        UserSettings.useDefaults();
    }

    function profile(contents) {
        return `<mulciberProfile version="1">${contents}</mulciberProfile>`;
    }

    function test_changes_in_the_window_are_saved_to_the_file_in_use() {
        const file = testFiles.url("changes.xml");
        testFiles.openProfile(file);
        const window = createTemporaryObject(mainComponent, testCase);
        const dialog = findChild(window, "settingsDialog");
        dialog.open();
        tryCompare(dialog, "opened", true);
        verify(findChild(window, "profilePath").text.endsWith("changes.xml"));
        verify(UserSettings.pathReason.includes("--profile"));

        findChild(window, "settingsTabs").currentIndex = 1;
        const box = findChild(window, "reverseZoomBox");
        tryCompare(box, "visible", true);
        mouseClick(box);
        compare(UserSettings.reverseZoom, true);
        UserSettings.panSpeed = 2;
        tryVerify(() => String(testFiles.read(file)).includes('<zoom reverse="true" />'));
        verify(String(testFiles.read(file)).includes('<pan speed="2" />'));
    }

    function test_the_memory_for_undo_can_be_chosen() {
        const window = createTemporaryObject(mainComponent, testCase);
        const model = (findChild(window, "viewport") as Viewport).document;
        compare(UserSettings.undoMemoryMib, 1024);
        UserSettings.undoMemoryMib = 1;
        compare(UserSettings.undoMemoryMib, 64);
        const dialog = findChild(window, "settingsDialog");
        dialog.open();
        tryCompare(dialog, "opened", true);
        const box = findChild(window, "undoMemoryBox");
        compare(box.value, 64);
        box.increase();
        box.valueModified();
        compare(UserSettings.undoMemoryMib, 320);
        model.addBox();
        verify(model.undoName !== "");
    }

    function test_settings_change_how_the_view_moves() {
        testFiles.write(testFiles.url("moves.xml"), profile(`<controls>
            <orbit speed="2" reverseHorizontal="true"/>
            <action id="camera.orbit"><input>Middle+Drag</input></action></controls>`));
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        verify(waitForRendering(view));
        const change = button => {
            const before = view.azimuth;
            mouseDrag(view, 300, 300, 60, 0, button);
            return view.azimuth - before;
        };
        const usual = change(Qt.RightButton);
        verify(usual !== 0);
        testFiles.openProfile(testFiles.url("moves.xml"));
        compare(change(Qt.RightButton), 0);
        fuzzyCompare(change(Qt.MiddleButton), -2 * usual, 0.01);
    }

    function test_shortcuts_follow_the_file() {
        compare(Controls.shortcuts["view.front"], ["1"]);
        testFiles.write(testFiles.url("keys.xml"), profile(`<controls>
            <action id="view.front"><input>ctrl+f</input></action></controls>`));
        testFiles.openProfile(testFiles.url("keys.xml"));
        compare(Controls.shortcuts["view.front"], ["Ctrl+F"]);
    }

    function test_uses_what_another_program_changes_in_the_file() {
        const file = testFiles.url("shared.xml");
        testFiles.write(file, profile('<view showFaults="false"/>'));
        testFiles.openProfile(file);
        compare(UserSettings.showFaults, false);
        // Not saved yet.
        UserSettings.panSpeed = 2;
        testFiles.write(file, profile('<view showFaults="true" style="wireframe"/><general units="in"/>'));
        UserSettings.checkFile();
        compare(UserSettings.showFaults, true);
        compare(UserSettings.viewStyle, 2);
        compare(UserSettings.unitName, "in");
        compare(UserSettings.panSpeed, 2);
        tryVerify(() => String(testFiles.read(file)).includes('<pan speed="2" />'));
        verify(String(testFiles.read(file)).includes('style="wireframe"'));

        // Half of a file that is being written.
        testFiles.write(file, "<mulciberProfile version=");
        UserSettings.checkFile();
        compare(UserSettings.viewStyle, 2);
        // Without being asked.
        testFiles.write(file, profile('<view style="xray"/>'));
        tryCompare(UserSettings, "viewStyle", 3);
    }

    function changesOf(transfer, id) {
        return Array.from(transfer.sections).find(section => section.id === id);
    }

    function test_importing_shows_the_changes_and_asks_about_programs() {
        const window = createTemporaryObject(mainComponent, testCase);
        const dialog = findChild(window, "profileDialog");
        const transfer = findChild(window, "profileTransfer");
        const area = findChild(window, "dropArea");
        const os = Qt.platform.os === "osx" ? "macos" : Qt.platform.os;
        const file = testFiles.url("from a friend.xml");
        testFiles.write(file, profile(`<general appearance="dark"/><controls>
            <action id="view.front"><input>F</input></action></controls>
            <slicer><path os="${os}">/tmp/evil\u202E.exe</path></slicer>`));
        area.offer([file]);
        compare(area.description, "Import settings from “from a friend.xml”");
        verify(area.finish([file]));
        tryCompare(dialog, "opened", true);
        // Nothing yet.
        compare(UserSettings.appearance, 0);
        compare(changesOf(transfer, 0).changes, ["Light or dark: same as the system → dark"]);
        compare(changesOf(transfer, 5).changes, ["Front: 1 → F", "Lay a face on the plate: F → nothing"]);
        const slicer = changesOf(transfer, 7);
        verify(!slicer.isChosen);
        verify(slicer.warning !== "");
        const command = slicer.changes.find(change => change.startsWith("Starting another program on "));
        verify(command.endsWith("the usual one → /tmp/evil\uFFFD.exe {file}"), command);

        mouseClick(findChild(window, "finishButton"));
        tryCompare(dialog, "visible", false);
        compare(UserSettings.appearance, 2);
        compare(Controls.shortcuts["view.front"], ["F"]);
        compare(Slicer.name, "Bambu Studio");

        // Only once it is chosen.
        dialog.importFrom(file);
        tryCompare(dialog, "opened", true);
        verify(!findChild(window, "finishButton").enabled);
        const list = findChild(window, "sectionList");
        // The boxes of the first import are removed now.
        waitForRendering(list);
        list.contentY = list.contentHeight - list.height;
        const box = findChild(list, "sectionBox7");
        mouseClick(box, 10, box.height / 2);
        verify(findChild(window, "finishButton").enabled);
        dialog.accept();
        verify(Slicer.commandLine.includes("evil"));
        verify(Slicer.isOwn);
        Slicer.current = 0;
        // Choosing another one doesn't forget it.
        compare(Slicer.name, "Bambu Studio");
        Slicer.current = 4;
        verify(Slicer.commandLine.includes("evil"));
        Slicer.reset();
        Slicer.current = 0;
    }

    function typeInto(field, text) {
        waitForPolish(field.Window.window);
        mouseClick(field);
        verify(field.activeFocus);
        field.selectAll();
        for (const key of text)
            keyClick(key);
        compare(field.text, text);
        keyClick(Qt.Key_Return);
    }

    function test_chooses_a_slicer_and_changes_its_command_line() {
        const window = createTemporaryObject(mainComponent, testCase);
        const dialog = findChild(window, "settingsDialog");
        dialog.openSlicer();
        tryCompare(dialog, "opened", true);
        const box = findChild(window, "slicerBox");
        const field = findChild(window, "slicerCommandField");
        const note = findChild(window, "slicerCommandNote");
        const files = findChild(window, "slicerFileBox");
        const reset = findChild(window, "resetSlicerButton");
        compare(box.count, 5);
        compare(box.currentIndex, 0);
        // What is installed on this computer isn't known.
        verify(box.textAt(0).startsWith("Bambu Studio"));
        compare(box.textAt(4), "Other program");
        verify(!findChild(window, "slicerNameField").visible);

        box.currentIndex = 2;
        box.activated(2);
        compare(Slicer.name, "PrusaSlicer");
        compare(files.currentIndex, 1);
        verify(!reset.enabled);
        window.requestActivate();
        tryCompare(window, "active", true);
        typeInto(field, "/bin/prusa");
        compare(Slicer.commandLine, "/bin/prusa");
        verify(note.text.startsWith("{file} is missing"), note.text);
        // Its name no longer says that it wasn't found, and it stays chosen.
        compare(box.textAt(2), "PrusaSlicer");
        compare(box.currentIndex, 2);
        typeInto(field, "sh -c {file}");
        verify(note.text.includes("batch files"), note.text);
        files.currentIndex = 0;
        files.activated(0);
        compare(Slicer.file, Slicer.Project);
        verify(findChild(window, "slicerFileNote").text.includes("Holes"));
        waitForPolish(window);
        mouseClick(reset);
        verify(!Slicer.isChanged);
        compare(files.currentIndex, 1);
        verify(!field.text.includes("sh -c"));

        box.currentIndex = 4;
        box.activated(4);
        const name = findChild(window, "slicerNameField");
        tryCompare(name, "visible", true);
        typeInto(name, " Mine ");
        compare(Slicer.name, "Mine");
        compare(window.windowActions["file.open_in_slicer"].text, "Open in Mine");
        Slicer.ownName = "";
        Slicer.current = 0;
    }

    function test_exports_and_resets_chosen_groups() {
        const window = createTemporaryObject(mainComponent, testCase);
        const dialog = findChild(window, "profileDialog");
        const transfer = findChild(window, "profileTransfer");
        const file = testFiles.url("exported.xml");
        UserSettings.showCube = false;
        UserSettings.zoomSpeed = 2;
        transfer.startExport();
        for (const section of [0, 2, 3, 4, 5])
            transfer.choose(section, false);
        transfer.exportTo(file);
        const text = String(testFiles.read(file));
        verify(text.includes('showCube="false"'));
        verify(!text.includes("<zoom"));

        dialog.chooseReset();
        tryCompare(dialog, "opened", true);
        verify(!transfer.canFinish);
        compare(changesOf(transfer, 1).changes, ["Show the view cube: no → yes"]);
        transfer.choose(1, true);
        mouseClick(findChild(window, "finishButton"));
        compare(UserSettings.showCube, true);
        compare(UserSettings.zoomSpeed, 2);
    }

    function test_every_setting_has_a_name() {
        const window = createTemporaryObject(mainComponent, testCase);
        const transfer = findChild(window, "profileTransfer");
        verify(transfer.startImport(Qt.resolvedUrl("../data/profile_v1.xml")));
        const changes = Array.from(transfer.sections).reduce((all, section) => all.concat(Array.from(section.changes)), []);
        verify(changes.length >= 20, "changes: " + changes.length);
        for (const change of changes)
            verify(!/^[a-z]/.test(change) && !/^[^:]*\//.test(change), change);
    }

    function test_says_if_a_file_has_no_settings() {
        const window = createTemporaryObject(mainComponent, testCase);
        const file = testFiles.url("other.xml");
        testFiles.write(file, "<html/>");
        findChild(window, "profileDialog").importFrom(file);
        const message = findChild(window, "messageDialog");
        tryCompare(message, "opened", true);
        verify(message.message.includes("other.xml"));
        verify(!findChild(window, "profileDialog").visible);

        // The file in use can't be replaced by an export.
        message.close();
        const used = testFiles.url("used.xml");
        testFiles.openProfile(used);
        const transfer = findChild(window, "profileTransfer");
        transfer.startExport();
        transfer.exportTo(used);
        tryCompare(message, "opened", true);
        verify(message.message.includes("in use"));
    }

    function test_asks_what_to_do_if_the_file_cannot_be_used() {
        testFiles.openProfile(testFiles.url("unplugged/profile.xml"));
        const window = createTemporaryObject(mainComponent, testCase);
        const dialog = findChild(window, "profileProblemDialog");
        tryCompare(dialog, "opened", true);
        verify(UserSettings.problem.includes("unplugged"));
        mouseClick(findChild(window, "retryButton"));
        compare(dialog.visible, true);
        mouseClick(findChild(window, "useDefaultsButton"));
        tryCompare(dialog, "visible", false);
        compare(UserSettings.path, "");
    }

    function test_tells_about_a_damaged_file_and_wrong_values() {
        testFiles.write(testFiles.url("damaged.xml"), "<mulciberProfile");
        testFiles.openProfile(testFiles.url("damaged.xml"));
        const window = createTemporaryObject(mainComponent, testCase);
        const bar = findChild(window, "noticeBar");
        verify(bar.visible);
        verify(bar.settingsText.includes("damaged.xml.damaged"));

        testFiles.write(testFiles.url("wrong.xml"), profile('<general appearance="pink"/>'));
        testFiles.openProfile(testFiles.url("wrong.xml"));
        compare(UserSettings.notes, ["general appearance: pink"]);
        verify(!bar.settingsText.includes("damaged"));
        verify(bar.visible);
    }

    function test_the_colors_of_the_view_can_be_changed() {
        UserSettings.showForNow(false);
        ViewColors.resetAll();
        const window = createTemporaryObject(mainComponent, testCase);
        const view = findChild(window, "viewport") as Viewport;
        const tabs = findChild(window, "settingsTabs");
        const [selection, background, xAxis] = [0, 3, 5];
        const usual = ViewColors.background;
        findChild(window, "settingsDialog").open();
        tabs.currentIndex = 6;
        const page = findChild(window, "colorsPage");
        tryCompare(page, "visible", true);
        verify(waitForPolish(window));
        const row = index => findItem(page, `viewColor${index}`);
        const reset = findChild(page, "resetColors");

        // None of the usual ones is hard to see.
        verify(ViewColors.items.every(item => item.warning === "" && !item.isOwn && item.name !== ""));
        verify(!reset.enabled);

        ViewColors.change(background, "#102030");
        compare(view.backgroundColor, "#102030");
        compare(view.activeHandleColor, "#ffffff");
        verify(row(background).modelData.isOwn);
        ViewColors.change(xAxis, "#112233");
        compare(view.xAxisColor, "#112233");
        compare(row(xAxis).modelData.warning, "Hard to see on the background");
        verify(waitForPolish(window));
        mouseClick(findItem(row(xAxis), "resetColor"));
        compare(view.xAxisColor, "#d32f2f");
        compare(row(xAxis).modelData.warning, "");

        // Dark has its own.
        mouseClick(findChild(page, "darkLook"));
        verify(ViewColors.isDark);
        verify(!ViewColors.items[background].isOwn);
        verify(view.backgroundColor.hslLightness < 0.5);
        mouseClick(findChild(page, "lightLook"));
        compare(view.backgroundColor, "#102030");

        for (const set of [0, 1]) {
            mouseClick(findItem(page, `colorSet${set}`));
            for (const dark of [true, false]) {
                UserSettings.showForNow(dark);
                verify(ViewColors.items.every(item => item.isOwn && item.warning === ""));
                compare(view.selectionColor, ViewColors.items[selection].color);
            }
        }
        mouseClick(reset);
        compare(view.backgroundColor, usual);
        verify(!ViewColors.hasOwn);
    }

    function findItem(item: Item, name: string): Item {
        if (item.objectName === name)
            return item;
        for (const child of item.children) {
            const found = findItem(child, name);
            if (found)
                return found;
        }
        return null;
    }
}
