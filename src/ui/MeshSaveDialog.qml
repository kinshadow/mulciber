import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Asks for the name of a selection in a mesh, so that it can be selected again later (AE3).
Dialog {
    id: dialog

    required property MeshEditTool tool

    readonly property string name: nameField.text.trim()

    anchors.centerIn: Overlay.overlay
    width: 400
    modal: true
    focus: true
    title: qsTr("Save %1").arg(tool.summary)
    onAboutToShow: nameField.text = tool.freeName()
    onOpened: {
        nameField.forceActiveFocus();
        nameField.selectAll();
    }
    onAccepted: tool.saveSelection(name)

    ColumnLayout {
        width: parent.width
        spacing: 8

        Label {
            text: qsTr("Name of the selection:")
        }
        TextField {
            id: nameField

            objectName: "selectionNameField"
            Layout.fillWidth: true
            selectByMouse: true
            maximumLength: 60
            Accessible.name: qsTr("Name of the selection")
            onAccepted: {
                if (dialog.name !== "")
                    dialog.accept();
            }
        }
        Label {
            objectName: "selectionNameNote"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: dialog.visible && dialog.tool.isNameUsed(dialog.name) ? qsTr("This name is used already. What was saved with it is replaced.") : qsTr("It is kept until you leave the mesh, also when the mesh changes.")
        }
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "selectionSaveButton"
            text: qsTr("Save")
            tip: qsTr("Puts it in the list beside the view, where a click selects it again.")
            enabled: dialog.name !== ""
            need: qsTr("Enter a name.")
            onClicked: dialog.accept()
        }
        PushButton {
            text: qsTr("Cancel")
            onClicked: dialog.reject()
        }
    }
}
