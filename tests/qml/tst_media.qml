import QtQuick
import QtMultimedia
import QtTest
import App

TestCase {
    id: testCase

    name: "MediaView"
    when: windowShown
    width: 700
    height: 300
    visible: true

    Component {
        id: viewComponent

        MediaView {
            width: 700
            height: 300
        }
    }

    // Proves that this platform's Qt includes the decoders for the formats we ship.
    function test_plays_video_and_audio() {
        const view = createTemporaryObject(viewComponent, testCase);
        view.volume = 0;
        view.source = Qt.resolvedUrl("../data/clip.webm");
        tryCompare(view.player, "hasVideo", true, 10000);
        compare(view.player.hasAudio, true);

        view.player.play();
        tryVerify(() => view.player.position > 0, 10000);
        compare(view.player.error, MediaPlayer.NoError);
    }

    function test_reports_a_file_that_cannot_be_played() {
        const view = createTemporaryObject(viewComponent, testCase);
        view.source = Qt.resolvedUrl("tst_media.qml");
        tryVerify(() => view.player.error !== MediaPlayer.NoError, 10000);
        verify(view.player.errorString !== "");
    }

    function test_formats_time() {
        compare(Formatter.duration(61000), "1:01");
    }
}
