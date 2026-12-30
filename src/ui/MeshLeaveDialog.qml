import QtQuick
import QtQuick.Controls

// Asks what to do with a part that isn't a solid after its mesh was edited (AE2).
Dialog {
    id: dialog

    required property MeshEditTool tool

    signal repairChosen

    anchors.centerIn: Overlay.overlay
    width: 480
    modal: true
    focus: true
    title: qsTr("The Part Isn't a Solid")

    Label {
        width: parent.width
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        text: qsTr("“%1” has holes or other faults, so it may not print well.").arg(dialog.tool.name)
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "meshLeaveRepair"
            text: qsTr("Repair")
            tip: qsTr("Leaves the mode and repairs the object.")
            onClicked: {
                dialog.accept();
                dialog.tool.leaveAsItIs();
                dialog.repairChosen();
            }
        }
        PushButton {
            objectName: "meshLeaveKeep"
            text: qsTr("Keep as It Is")
            tip: qsTr("Leaves the mode. The object list shows that something is wrong.")
            onClicked: {
                dialog.accept();
                dialog.tool.leaveAsItIs();
            }
        }
        PushButton {
            objectName: "meshLeaveBack"
            text: qsTr("Go Back to Editing")
            tip: qsTr("Nothing is lost. The part can be mended here, or changes taken back.")
            onClicked: dialog.reject()
        }
    }
}
