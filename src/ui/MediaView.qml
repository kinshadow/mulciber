import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

// Plays an audio or video file.
ColumnLayout {
    id: root

    property alias source: player.source
    property alias volume: volumeSlider.value
    readonly property alias player: player

    signal openRequested

    MediaPlayer {
        id: player

        videoOutput: videoArea
        audioOutput: AudioOutput {
            volume: volumeSlider.value
        }
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        VideoOutput {
            id: videoArea

            anchors.fill: parent
        }

        Label {
            anchors.centerIn: parent
            width: parent.width - 48
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: text !== ""
            text: {
                if (player.error !== MediaPlayer.NoError)
                    return qsTr("Can't play this file: %1").arg(player.errorString);
                if (player.source.toString() === "")
                    return qsTr("Open an audio or video file to play it.");
                if (player.hasAudio && !player.hasVideo)
                    return qsTr("Audio only");
                return "";
            }
        }
    }

    RowLayout {
        Layout.margins: 12
        spacing: 12

        Button {
            text: qsTr("Open…")
            onClicked: root.openRequested()
        }

        Button {
            readonly property bool playing: player.playbackState === MediaPlayer.PlayingState

            enabled: player.hasAudio || player.hasVideo
            text: playing ? qsTr("Pause") : qsTr("Play")
            onClicked: playing ? player.pause() : player.play()
        }

        Slider {
            Layout.fillWidth: true
            enabled: player.seekable
            to: Math.max(1, player.duration)
            value: player.position
            onMoved: player.position = value
            Accessible.name: qsTr("Position")
        }

        Label {
            text: Formatter.duration(player.position) + " / " + Formatter.duration(player.duration)
        }

        Label {
            text: qsTr("Volume")
        }

        Slider {
            id: volumeSlider

            Layout.preferredWidth: 100
            value: 0.8
            Accessible.name: qsTr("Volume")
        }
    }
}
