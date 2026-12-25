import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window

    property url initialFile

    // Read by --self-check.
    readonly property alias graphicsApi: graphicsLabel.api

    function openFile(file: url) {
        tabs.currentIndex = 1;
        mediaView.source = file;
        mediaView.player.play();
    }

    width: 900
    height: 600
    minimumWidth: 640
    minimumHeight: 400
    visible: true
    title: Application.displayName

    Component.onCompleted: {
        if (initialFile.toString() !== "")
            openFile(initialFile);
    }

    Settings {
        category: "window"
        property alias width: window.width
        property alias height: window.height
        property alias volume: mediaView.volume
    }

    FileDialog {
        id: openDialog

        currentFolder: StandardPaths.writableLocation(StandardPaths.MoviesLocation)
        nameFilters: [qsTr("Media files (*.webm *.mkv *.mp4 *.mov *.ogg *.opus *.flac *.mp3 *.wav)"), qsTr("All files (*)")]
        onAccepted: window.openFile(selectedFile)
    }

    Action {
        id: openAction

        text: qsTr("&Open…")
        shortcut: StandardKey.Open
        onTriggered: openDialog.open()
    }

    Action {
        id: quitAction

        text: qsTr("&Quit")
        shortcut: StandardKey.Quit
        onTriggered: Qt.quit()
    }

    Action {
        id: fullScreenAction

        text: qsTr("&Full Screen")
        shortcut: StandardKey.FullScreen
        checkable: true
        checked: window.visibility === Window.FullScreen
        onTriggered: window.visibility === Window.FullScreen ? window.showNormal() : window.showFullScreen()
    }

    menuBar: MenuBar {
        Menu {
            title: qsTr("&File")

            MenuItem {
                action: openAction
            }
            MenuSeparator {}
            MenuItem {
                action: quitAction
            }
        }

        Menu {
            title: qsTr("&View")

            MenuItem {
                action: fullScreenAction
            }
        }
    }

    header: TabBar {
        id: tabs

        TabButton {
            text: qsTr("Graphics")
        }
        TabButton {
            text: qsTr("Media")
        }
    }

    footer: ToolBar {
        // Useful when a problem appears on only one platform.
        Label {
            id: graphicsLabel

            readonly property string api: {
                switch (GraphicsInfo.api) {
                case GraphicsInfo.Software:
                    return qsTr("Software");
                case GraphicsInfo.OpenGL:
                    return "OpenGL";
                case GraphicsInfo.Direct3D11:
                    return "Direct3D 11";
                case GraphicsInfo.Direct3D12:
                    return "Direct3D 12";
                case GraphicsInfo.Vulkan:
                    return "Vulkan";
                case GraphicsInfo.Metal:
                    return "Metal";
                default:
                    return qsTr("Unknown");
                }
            }

            anchors.fill: parent
            anchors.leftMargin: 12
            verticalAlignment: Text.AlignVCenter
            text: qsTr("Graphics: %1").arg(api)
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabs.currentIndex

        GraphicsView {}

        MediaView {
            id: mediaView

            onOpenRequested: openDialog.open()
        }
    }
}
