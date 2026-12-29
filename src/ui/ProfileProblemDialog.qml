import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Asks what to do when the user's settings can't be used.
Dialog {
    id: dialog

    anchors.centerIn: Overlay.overlay
    width: 520
    modal: true
    closePolicy: Popup.NoAutoClose
    title: qsTr("Your settings can't be used")

    ColumnLayout {
        anchors.fill: parent
        spacing: 16

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: UserSettings.problem
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight

            PushButton {
                objectName: "retryButton"
                text: qsTr("Try Again")
                tip: qsTr("Reads the file again.")
                onClicked: UserSettings.retry()
            }
            PushButton {
                objectName: "useDefaultsButton"
                text: qsTr("Use Defaults for Now")
                tip: qsTr("Starts with the usual settings. The file stays as it is.")
                onClicked: UserSettings.useDefaults()
            }
        }
    }
}
