import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Chooses the program for "Open in Bambu Studio".
RowLayout {
    spacing: 12

    Label {
        text: qsTr("Slicer")
    }
    Label {
        objectName: "slicerPath"
        Layout.fillWidth: true
        elide: Text.ElideMiddle
        textFormat: Text.PlainText
        text: Slicer.path === "" ? qsTr("Bambu Studio wasn't found") : Slicer.path
    }
    Button {
        text: qsTr("Choose…")
        onClicked: programDialog.open()
        Accessible.name: qsTr("Choose the slicer")
    }
    Button {
        objectName: "resetSlicerButton"
        text: qsTr("Find Bambu Studio")
        enabled: Slicer.chosenPath !== ""
        onClicked: Slicer.reset()
    }

    FileDialog {
        id: programDialog

        title: qsTr("Choose a program")
        onAccepted: Slicer.choose(selectedFile)
    }
}
