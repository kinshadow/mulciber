import QtQuick
import QtQuick.Controls

// Says what changes when the mesh of a part is edited, before that begins.
Dialog {
    id: dialog

    required property MeshEditTool tool

    readonly property bool hasCopies: tool.copyCount > 1

    anchors.centerIn: Overlay.overlay
    width: 480
    modal: true
    focus: true
    title: qsTr("Edit the Mesh?")
    onRejected: tool.isActive = false

    Label {
        objectName: "meshEnterText"
        width: parent.width
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        text: {
            const lines = [];
            if (dialog.tool.losesSettings)
                lines.push(qsTr("“%1” becomes a plain mesh. Its sizes or its text can't be changed afterwards.").arg(dialog.tool.name));
            if (dialog.hasCopies)
                lines.push(qsTr("The object has %1 copies. What you change shows on all of them, unless you make this one separate.").arg(dialog.tool.copyCount.toLocaleString(Qt.locale(), "f", 0)));
            return lines.join("\n\n");
        }
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "meshEnterAll"
            text: dialog.hasCopies ? qsTr("Change All Copies") : qsTr("Edit Mesh")
            tip: dialog.hasCopies ? qsTr("They stay alike.") : ""
            onClicked: {
                dialog.accept();
                dialog.tool.enter(false);
            }
        }
        PushButton {
            objectName: "meshEnterAlone"
            visible: dialog.hasCopies
            text: qsTr("Only This One")
            tip: qsTr("Makes this copy an object of its own.")
            onClicked: {
                dialog.accept();
                dialog.tool.enter(true);
            }
        }
        PushButton {
            text: qsTr("Cancel")
            onClicked: dialog.reject()
        }
    }
}
