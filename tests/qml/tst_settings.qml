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
}
