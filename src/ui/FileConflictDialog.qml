import QtQuick
import QtQuick.Controls

// Another program changed the open file. Asks which version to use, when that is noticed or when the
// user saves.
Dialog {
    id: dialog

    property bool isSaving: false
    property string name
    property bool hasChanges: false

    signal reloadChosen
    signal replaceChosen
    signal saveAsChosen

    function ask(saving: bool) {
        isSaving = saving;
        open();
    }

    anchors.centerIn: Overlay.overlay
    width: 520
    modal: true
    focus: true
    title: isSaving ? qsTr("Replace the other version?") : qsTr("Load the new version?")

    Label {
        width: parent.width
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        text: {
            const what = qsTr("Another program changed “%1”.").arg(dialog.name);
            if (dialog.isSaving)
                return qsTr("%1 If you replace it, what that program saved is lost.").arg(what);
            return dialog.hasChanges ? qsTr("%1 If you load it, your unsaved changes are lost.").arg(what) : what;
        }
    }

    footer: DialogButtonBox {
        // One button, since the box keeps the place of a hidden one.
        PushButton {
            objectName: "useOneButton"
            text: dialog.isSaving ? qsTr("Replace") : qsTr("Load New Version")
            tip: dialog.isSaving ? qsTr("Writes this document over the new version of the file.") : qsTr("Drops your changes and opens the file again.")
            onClicked: {
                dialog.accept();
                if (dialog.isSaving)
                    dialog.replaceChosen();
                else
                    dialog.reloadChosen();
            }
        }
        PushButton {
            objectName: "saveCopyButton"
            visible: dialog.isSaving || dialog.hasChanges
            text: qsTr("Save As…")
            tip: qsTr("Writes this document to another file.")
            onClicked: {
                dialog.accept();
                dialog.saveAsChosen();
            }
        }
        PushButton {
            objectName: "keepButton"
            text: dialog.isSaving ? qsTr("Cancel") : qsTr("Keep This Version")
            tip: dialog.isSaving ? "" : qsTr("Goes on with this document. Saving will ask again.")
            onClicked: dialog.reject()
        }
    }
}
