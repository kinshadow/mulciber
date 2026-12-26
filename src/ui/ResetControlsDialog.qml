import QtQuick
import QtQuick.Controls

Dialog {
    anchors.centerIn: Overlay.overlay
    width: 400
    modal: true
    title: qsTr("Reset all controls?")
    standardButtons: Dialog.Reset | Dialog.Cancel

    Label {
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("Every key, button and gesture gets its first meaning again. Speeds and directions stay.")
    }
}
