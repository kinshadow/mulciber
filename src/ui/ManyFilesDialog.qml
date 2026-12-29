import QtQuick
import QtQuick.Controls

// Asks before a folder with many files is read.
Dialog {
    id: dialog

    property int fileCount: 0
    property list<url> files
    property point spot

    function ask(urls: list<url>, count: int, place: point) {
        files = urls;
        fileCount = count;
        spot = place;
        open();
    }

    anchors.centerIn: Overlay.overlay
    width: 420
    modal: true
    title: qsTr("Add all files in the folder?")

    footer: DialogButtonBox {
        PushButton {
            objectName: "addFolderButton"
            text: qsTr("&Add All")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        PushButton {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }

    Label {
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("It has %1 files that Mulciber can open. That many can take a while.").arg(dialog.fileCount)
    }
}
