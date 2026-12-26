import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Lists what saving loses, and lets the user cancel it.
Dialog {
    id: dialog

    property list<string> notes: []

    function ask(newNotes: list<string>) {
        notes = newNotes;
        open();
    }

    anchors.centerIn: Overlay.overlay
    width: 520
    modal: true
    title: qsTr("Save with these changes?")
    standardButtons: Dialog.Save | Dialog.Cancel

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("This can't be saved as it is:")
        }
        ListView {
            objectName: "saveNotes"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 240)
            clip: true
            spacing: 8
            model: dialog.notes
            delegate: Label {
                required property string modelData

                width: ListView.view.width
                wrapMode: Text.Wrap
                // Has names from the file.
                textFormat: Text.PlainText
                text: "• " + modelData
            }
            ScrollBar.vertical: ScrollBar {}
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Cancel to undo changes first, or to save under another name.")
        }
    }
}
