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

            Button {
                objectName: "retryButton"
                text: qsTr("Try Again")
                onClicked: UserSettings.retry()
            }
            Button {
                objectName: "useDefaultsButton"
                text: qsTr("Use Defaults for Now")
                onClicked: UserSettings.useDefaults()
            }
        }
    }
}
