pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// The program for "Open in Bambu Studio", and how it is started.
ColumnLayout {
    id: page

    signal escaped

    spacing: 8

    component Name: Label {
        Layout.preferredWidth: 110
    }

    component Entry: TextField {
        id: entry

        required property string value
        required property string name

        signal entered(string text)

        Layout.fillWidth: true
        text: value
        selectByMouse: true
        Accessible.name: name
        onEditingFinished: {
            entered(text);
            // Shows what it became.
            text = Qt.binding(() => entry.value);
        }
        Keys.onEscapePressed: {
            text = Qt.binding(() => entry.value);
            page.escaped();
        }
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("File → Open in %1 starts this program with your model.").arg(Slicer.name)
        textFormat: Text.PlainText
    }
    RowLayout {
        spacing: 12

        Name {
            text: qsTr("Slicer")
        }
        ComboBox {
            objectName: "slicerBox"
            Layout.preferredWidth: 240
            model: Slicer.choices
            currentIndex: Slicer.current
            onActivated: index => {
                Slicer.current = index;
                // Choosing ends the binding, and a new list begins at its start.
                currentIndex = Qt.binding(() => Slicer.current);
            }
            onModelChanged: currentIndex = Qt.binding(() => Slicer.current)
            Accessible.name: qsTr("Slicer")
        }
        PushButton {
            objectName: "chooseSlicerButton"
            text: qsTr("Choose Program…")
            tip: qsTr("Makes the command line for a program on this computer.")
            onClicked: programDialog.open()
        }
    }
    RowLayout {
        visible: Slicer.isOwn
        spacing: 12

        Name {
            text: qsTr("Name")
        }
        Entry {
            objectName: "slicerNameField"
            name: qsTr("Name of the slicer")
            value: Slicer.ownName
            placeholderText: Slicer.name
            onEntered: text => Slicer.ownName = text
        }
    }
    RowLayout {
        spacing: 12

        Name {
            text: qsTr("Command line")
        }
        Entry {
            objectName: "slicerCommandField"
            name: qsTr("Command line")
            value: Slicer.commandLine
            placeholderText: qsTr("\"Path of the program\" {file}")
            onEntered: text => Slicer.commandLine = text
        }
        PushButton {
            objectName: "resetSlicerButton"
            text: qsTr("Reset")
            tip: qsTr("Goes back to the usual command line and file.")
            need: qsTr("These are the usual ones.")
            enabled: Slicer.isChanged
            onClicked: Slicer.reset()
            Accessible.name: qsTr("Reset the slicer")
        }
    }
    Label {
        objectName: "slicerCommandNote"
        Layout.fillWidth: true
        Layout.leftMargin: 122
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        font.bold: Slicer.problem !== ""
        text: Slicer.problem !== "" ? Slicer.problem : qsTr("{file} stands for the model. Put quotation marks around a path with spaces.")
    }
    RowLayout {
        spacing: 12

        Name {
            text: qsTr("Send")
        }
        ComboBox {
            objectName: "slicerFileBox"
            Layout.preferredWidth: 240
            // In the order of Slicer.File.
            model: [qsTr("The project"), qsTr("A plain 3MF"), qsTr("An STL")]
            currentIndex: Slicer.file
            onActivated: index => {
                Slicer.file = index;
                currentIndex = Qt.binding(() => Slicer.file);
            }
            Accessible.name: qsTr("What the slicer gets")
        }
    }
    Label {
        objectName: "slicerFileNote"
        Layout.fillWidth: true
        Layout.leftMargin: 122
        visible: text !== ""
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        text: Slicer.fileNote
    }

    FileDialog {
        id: programDialog

        title: qsTr("Choose a program")
        onAccepted: Slicer.chooseProgram(selectedFile)
    }
}
