import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Tells about updates above the status bar. Never in the way of working, so it isn't a dialog.
ToolBar {
    id: bar

    // Closes the app and starts it again, after asking about unsaved changes.
    signal restartRequested
    signal notesRequested

    readonly property int notice: Updates.notice

    visible: notice !== Updates.None

    component BarButton: PushButton {}

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 8

        Label {
            objectName: "updateText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: Updates.text
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        ProgressBar {
            visible: bar.notice === Updates.Downloading
            Layout.preferredWidth: 160
            value: Updates.progress
            Accessible.name: qsTr("Progress")
        }
        BarButton {
            objectName: "updateYesButton"
            visible: bar.notice === Updates.Question
            text: qsTr("Yes")
            onClicked: Updates.answer(true)
        }
        BarButton {
            objectName: "updateNoButton"
            visible: bar.notice === Updates.Question
            text: qsTr("No")
            onClicked: Updates.answer(false)
        }
        BarButton {
            objectName: "updateNotesButton"
            visible: bar.notice === Updates.Found || bar.notice === Updates.Ready
            text: qsTr("What's New…")
            tip: qsTr("Shows what is new in it.")
            onClicked: bar.notesRequested()
        }
        BarButton {
            objectName: "updateButton"
            visible: bar.notice === Updates.Found && Updates.canInstall
            text: qsTr("Update")
            tip: qsTr("Downloads the new version. It asks again before it installs it.")
            onClicked: Updates.download()
        }
        BarButton {
            objectName: "downloadPageButton"
            visible: bar.notice === Updates.Unavailable || bar.notice === Updates.Failed || (bar.notice === Updates.Found && !Updates.canInstall)
            text: qsTr("Open the Download Page")
            tip: qsTr("Opens the page in the browser, to download it yourself.")
            onClicked: Updates.openDownloadPage()
        }
        BarButton {
            objectName: "updateRetryButton"
            visible: bar.notice === Updates.Failed
            text: qsTr("Try Again")
            onClicked: Updates.retry()
        }
        BarButton {
            objectName: "updateRestartButton"
            visible: bar.notice === Updates.Ready || bar.notice === Updates.WhenClosed
            text: qsTr("Restart to Update")
            tip: qsTr("Asks about unsaved changes first.")
            onClicked: bar.restartRequested()
        }
        BarButton {
            objectName: "updateWhenClosedButton"
            visible: bar.notice === Updates.Ready
            text: qsTr("When I Close Mulciber")
            tip: qsTr("Installs it when the app closes, so that you can go on now.")
            onClicked: Updates.installWhenClosed()
        }
        BarButton {
            objectName: "updateCancelButton"
            visible: bar.notice === Updates.Checking || bar.notice === Updates.Downloading
            text: qsTr("Cancel")
            onClicked: Updates.cancel()
        }
        BarButton {
            objectName: "updateSkipButton"
            visible: bar.notice === Updates.Found
            text: qsTr("Skip This Version")
            tip: qsTr("Says nothing more about this version. The next one is offered again.")
            onClicked: Updates.skip()
        }
        BarButton {
            objectName: "updateLaterButton"
            visible: bar.notice === Updates.Found || bar.notice === Updates.Ready
            text: qsTr("Later")
            tip: qsTr("Asks again another time.")
            onClicked: Updates.later()
        }
        BarButton {
            objectName: "updateCloseButton"
            visible: bar.notice === Updates.NothingNew || bar.notice === Updates.Failed || bar.notice === Updates.Unavailable
            text: qsTr("Close")
            onClicked: Updates.later()
        }
    }
}
