import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Asks for the unit of a file that doesn't say it, or for how to read a file again that says something
// wrong.
Dialog {
    id: dialog

    property string fileName
    property int fileCount: 1
    // The largest side, in the unit of the files.
    property double size: 0

    // 0 if the files shouldn't be opened.
    signal chosen(millimeters: double)
    // `up` is a number from mulciber::Up.
    signal chosenAgain(file: url, millimeters: double, up: int)

    // The file to read again, or empty if this is about files that are being opened.
    property url openFile
    readonly property bool isAgain: openFile.toString() !== ""
    // Of the open file, if it is none of the usual ones.
    property double otherUnit: 0

    // For `count` files, of which `name` is the first.
    function ask(name: string, count: int, largestSide: double) {
        openFile = "";
        otherUnit = 0;
        fileName = name;
        fileCount = count;
        size = largestSide;
        // The unit that gives something that fits on a printer.
        const fitting = [2, 4, 1, 0, 3].find(i => size * units[i].millimeters >= 1 && size * units[i].millimeters <= 300);
        unitBox.currentIndex = fitting ?? 0;
        open();
    }

    // For the file that `model` has imported.
    function askAgain(model: DocumentModel) {
        openFile = model.importedFile;
        fileName = model.displayName;
        fileCount = 1;
        size = model.importedSize;
        otherUnit = usualUnits.some(unit => unit.millimeters === model.importedUnit) ? 0 : model.importedUnit;
        unitBox.currentIndex = units.findIndex(unit => unit.millimeters === model.importedUnit);
        upBox.currentIndex = model.importedUp;
        open();
    }

    readonly property list<var> units: otherUnit > 0 ? [...usualUnits,
        {
            text: qsTr("%1 mm, as the file says").arg(Number(otherUnit.toPrecision(6)).toLocaleString(Qt.locale(), "g", 6)),
            millimeters: otherUnit
        }
    ] : usualUnits
    readonly property list<var> usualUnits: [
        {
            text: qsTr("Millimeters"),
            millimeters: 1
        },
        {
            text: qsTr("Centimeters"),
            millimeters: 10
        },
        {
            text: qsTr("Meters"),
            millimeters: 1000
        },
        {
            text: qsTr("Micrometers"),
            millimeters: 0.001
        },
        {
            text: qsTr("Inches"),
            millimeters: 25.4
        }
    ]

    anchors.centerIn: Overlay.overlay
    width: 460
    modal: true
    title: isAgain ? qsTr("Open Again") : fileCount > 1 ? qsTr("Which unit do these files use?") : qsTr("Which unit does this file use?")
    standardButtons: Dialog.Open | Dialog.Cancel
    onAccepted: {
        const millimeters = units[unitBox.currentIndex].millimeters;
        if (isAgain) {
            chosenAgain(openFile, millimeters, upBox.currentIndex);
        } else {
            chosen(millimeters);
        }
    }
    onRejected: {
        if (!isAgain) {
            chosen(0);
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: dialog.isAgain ? qsTr("If “%1” has the wrong size, or lies on its side, choose what is right. It is then read again.").arg(dialog.fileName) : dialog.fileCount > 1 ? qsTr("“%1” and others don't say (%2 files), and in millimeters they would be unusually small or large.").arg(dialog.fileName).arg(dialog.fileCount) : qsTr("“%1” doesn't say, and in millimeters it would be unusually small or large.").arg(dialog.fileName)
        }
        ComboBox {
            id: unitBox

            objectName: "unitBox"
            Layout.fillWidth: true
            Accessible.name: qsTr("Unit")
            model: dialog.units
            textRole: "text"
        }
        ComboBox {
            id: upBox

            objectName: "upBox"
            Layout.fillWidth: true
            visible: dialog.isAgain
            Accessible.name: qsTr("What is up")
            // In the order of mulciber::Up.
            model: [qsTr("Up as it was read"), qsTr("Up is Y"), qsTr("Up is X"), qsTr("Upside down"), qsTr("Up is −Y"), qsTr("Up is −X")]
        }
        Label {
            objectName: "unitResult"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: {
                const millimeters = dialog.size * (dialog.units[unitBox.currentIndex]?.millimeters ?? 1);
                return qsTr("The largest side is then %1 %2.").arg(Number((millimeters / UserSettings.unitMillimeters).toPrecision(4)).toLocaleString(Qt.locale(), "g", 6)).arg(UserSettings.unitName);
            }
        }
    }
}
