import QtQuick
import QtQuick.Controls

// Asks whether files take the place of what is open, or are added to it.
Dialog {
    id: dialog

    property string fileName
    // A 3MF file is opened as it is, and other models make a new project.
    property bool isProject: false
    property int fileCount: 1

    signal openChosen
    signal addChosen
    signal windowChosen

    // About `count` files. `name` is the project if there is one.
    function ask(name: string, hasProject: bool, count: int) {
        fileName = name;
        isProject = hasProject;
        fileCount = count;
        open();
    }

    anchors.centerIn: Overlay.overlay
    width: 520
    modal: true
    title: {
        if (isProject)
            return fileCount > 1 ? qsTr("Open a project, or add all files?") : qsTr("Open the project, or add its objects?");
        return fileCount > 1 ? qsTr("Make a new project, or add these files?") : qsTr("Make a new project, or add this file?");
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "openProjectButton"
            text: dialog.isProject ? qsTr("&Open as Project") : qsTr("&New Project")
            tip: dialog.isProject ? qsTr("Opens it as it is, with its plates and settings, in place of this document.") : qsTr("Starts a new document with its objects, in place of this one.")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                dialog.close();
                dialog.openChosen();
            }
        }
        PushButton {
            objectName: "newWindowButton"
            text: qsTr("New &Window")
            tip: qsTr("Keeps this document, and opens the files in a window of their own.")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                dialog.close();
                dialog.windowChosen();
            }
        }
        PushButton {
            objectName: "addObjectsButton"
            text: dialog.fileCount > 1 ? qsTr("&Add All") : qsTr("&Add Its Objects")
            tip: qsTr("Keeps this document, and adds what is in the files.")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                dialog.close();
                dialog.addChosen();
            }
        }
        PushButton {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }

    Label {
        width: parent.width
        wrapMode: Text.Wrap
        // Has names of files.
        textFormat: Text.PlainText
        text: {
            const keeps = qsTr("When adding, the objects of each file stay as they are to each other.");
            if (!dialog.isProject) {
                const what = dialog.fileCount > 1 ? qsTr("%1 files").arg(dialog.fileCount) : qsTr("“%1”").arg(dialog.fileName);
                return [qsTr("A new project with %1 takes the place of what is open.").arg(what), keeps].join(" ");
            }
            const start = qsTr("As a project, “%1” takes the place of what is open, with its plates and print settings.").arg(dialog.fileName);
            const rest = dialog.fileCount > 2 ? qsTr("The other %1 files are then added to it.").arg(dialog.fileCount - 1) : dialog.fileCount > 1 ? qsTr("The other file is then added to it.") : "";
            return [start, rest, keeps, qsTr("Plates and the project's print settings are left behind.")].filter(text => text !== "").join(" ");
        }
    }
}
