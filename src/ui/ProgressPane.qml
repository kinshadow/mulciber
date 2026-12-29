import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shows how far something is that runs in the background.
Pane {
    id: pane

    required property string text
    required property double progress

    signal canceled

    width: 360

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            elide: Text.ElideMiddle
            textFormat: Text.PlainText
            text: pane.text
        }
        ProgressBar {
            Layout.fillWidth: true
            value: pane.progress
            Accessible.name: qsTr("Progress")
        }
        PushButton {
            objectName: "cancelButton"
            Layout.alignment: Qt.AlignRight
            text: qsTr("Cancel")
            onClicked: pane.canceled()
        }
    }
}
