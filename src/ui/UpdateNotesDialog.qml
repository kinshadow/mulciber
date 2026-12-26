import QtQuick
import QtQuick.Controls

// What is new in the version that was found.
Dialog {
    anchors.centerIn: Overlay.overlay
    width: 640
    height: 480
    modal: true
    title: qsTr("What's New in Mulciber %1").arg(Updates.version)
    standardButtons: Dialog.Close

    ScrollView {
        anchors.fill: parent

        TextArea {
            objectName: "updateNotes"
            readOnly: true
            wrapMode: TextArea.Wrap
            textFormat: TextEdit.MarkdownText
            text: Updates.notes
            Accessible.name: qsTr("What's new")
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
    }
}
