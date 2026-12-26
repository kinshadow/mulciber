import QtQuick
import QtTest
import App

TestCase {
    id: testCase

    name: "Updates"
    when: windowShown
    visible: true
    width: 100
    height: 100

    property var window: null

    Component {
        id: windowComponent

        Main {
            visible: true
        }
    }

    function init() {
        testFiles.openProfile(testFiles.url("profile_updates_" + Math.random() + ".xml"));
        testReleases.setLastCheck(1000);
        testReleases.turnOff();
        testReleases.publish("installer");
        window = createTemporaryObject(windowComponent, testCase);
        verify(window);
        window.requestActivate();
        tryCompare(window, "active", true);
    }

    function cleanup() {
        testReleases.turnOff();
    }

    function button(name: string): var {
        return findChild(window, name);
    }

    function press(name: string) {
        const target = button(name);
        tryCompare(target, "visible", true);
        waitForItemPolished(target.parent);
        mouseClick(target);
    }

    function wait_for(notice: int) {
        tryVerify(() => Updates.notice === notice, 5000, "the notice is " + Updates.notice);
    }

    function test_asks_before_it_contacts_anything() {
        testReleases.start(true);
        compare(Updates.notice, Updates.Question);
        verify(!window.hasOpenDialog);
        verify(button("updateBar").visible);
        wait(200);
        compare(testReleases.requestCount(), 0);

        press("updateNoButton");
        compare(Updates.notice, Updates.None);
        verify(!button("updateBar").visible);
        verify(UserSettings.saidWhetherToCheck);
        wait(200);
        compare(testReleases.requestCount(), 0);

        // At the next start, it doesn't ask again.
        testReleases.start(true);
        compare(Updates.notice, Updates.None);
        compare(testReleases.requestCount(), 0);
    }

    function test_yes_looks_at_once_and_shows_what_is_new() {
        testReleases.start(true);
        press("updateYesButton");
        wait_for(Updates.Found);
        verify(Updates.text.includes("1.2.3"));
        press("updateNotesButton");
        const dialog = findChild(window, "updateNotesDialog");
        tryCompare(dialog, "opened", true);
        verify(findChild(dialog, "updateNotes").getText(0, 100).startsWith("Größer and better"));
        dialog.close();
        // Nothing is downloaded until the user says so.
        compare(testReleases.requestCount(), 3);
    }

    function test_checks_once_a_day() {
        UserSettings.checkForUpdates = true;
        testReleases.setLastCheck(23);
        testReleases.start(true);
        wait(200);
        compare(testReleases.requestCount(), 0);
        testReleases.setLastCheck(25);
        testReleases.start(true);
        wait_for(Updates.Found);
        testReleases.start(true);
        wait(200);
        compare(testReleases.requestCount(), 0);
        // Other settings don't matter.
        testReleases.setLastCheck(25);
        UserSettings.showCube = !UserSettings.showCube;
        wait(200);
        compare(testReleases.requestCount(), 0);
    }

    function test_downloads_and_then_waits_for_the_user() {
        testReleases.start(true);
        Updates.check();
        wait_for(Updates.Found);
        press("updateButton");
        wait_for(Updates.Ready);
        press("updateWhenClosedButton");
        compare(Updates.notice, Updates.WhenClosed);
        verify(button("updateRestartButton").visible);
    }

    function test_downloads_by_itself_only_if_that_is_set() {
        UserSettings.downloadUpdates = true;
        UserSettings.checkForUpdates = true;
        testReleases.start(true);
        wait_for(Updates.Ready);
    }

    function test_restarting_asks_about_unsaved_changes() {
        testReleases.start(true);
        Updates.check();
        wait_for(Updates.Found);
        Updates.download();
        wait_for(Updates.Ready);
        const model = (findChild(window, "viewport") as Viewport).document;
        model.addBox();
        verify(model.hasChanges);
        press("updateRestartButton");
        const dialog = findChild(window, "changesDialog");
        tryCompare(dialog, "opened", true);
        verify(window.visible);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        verify(window.visible);
        compare(Updates.notice, Updates.Ready);
    }

    function test_a_skipped_version_is_offered_only_if_asked_for() {
        UserSettings.checkForUpdates = true;
        testReleases.start(true);
        wait_for(Updates.Found);
        press("updateSkipButton");
        compare(Updates.notice, Updates.None);
        testReleases.setLastCheck(25);
        testReleases.start(true);
        tryVerify(() => testReleases.requestCount() === 3);
        wait(200);
        compare(Updates.notice, Updates.None);
        Updates.check();
        wait_for(Updates.Found);
    }

    function test_later_hides_it_until_the_next_start() {
        testReleases.start(true);
        Updates.check();
        wait_for(Updates.Found);
        press("updateLaterButton");
        compare(Updates.notice, Updates.None);
    }

    function test_a_copy_that_cannot_replace_itself_shows_the_download_page() {
        testReleases.start(false);
        Updates.check();
        wait_for(Updates.Found);
        verify(button("downloadPageButton").visible);
        verify(!button("updateButton").visible);
        Updates.download();
        compare(Updates.notice, Updates.Found);
    }

    function test_being_offline_matters_only_if_the_user_asked() {
        testReleases.goOffline();
        UserSettings.checkForUpdates = true;
        testReleases.start(true);
        tryVerify(() => testReleases.requestCount() > 0);
        wait(300);
        compare(Updates.notice, Updates.None);
        Updates.check();
        wait_for(Updates.Failed);
        testReleases.publishNothing();
        press("updateRetryButton");
        wait_for(Updates.NothingNew);
        press("updateCloseButton");
        compare(Updates.notice, Updates.None);
    }

    function test_refuses_an_installer_that_was_changed() {
        testReleases.publish("Installer");
        testReleases.start(true);
        Updates.check();
        wait_for(Updates.Found);
        Updates.download();
        wait_for(Updates.Failed);
        verify(!Updates.restart(""));
        testReleases.publish("installer");
        press("updateRetryButton");
        wait_for(Updates.Ready);
    }

    function test_says_why_it_does_not_look() {
        testReleases.turnOff();
        compare(Updates.notice, Updates.None);
        Updates.check();
        compare(Updates.notice, Updates.Unavailable);
        verify(Updates.text !== "");
        press("updateCloseButton");
        compare(Updates.notice, Updates.None);
    }
}
