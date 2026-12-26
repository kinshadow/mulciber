import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Asks for the unit of a file that doesn't say it.
Dialog {
    id: dialog

    property string fileName
    property int fileCount: 1
    // The largest side, in the unit of the files.
    property double size: 0

    // 0 if the files shouldn't be opened.
    signal chosen(millimeters: double)

    // For `count` files, of which `name` is the first.
    function ask(name: string, count: int, largestSide: double) {
        fileName = name;
        fileCount = count;
        size = largestSide;
        // The unit that gives something that fits on a printer.
        const fitting = [2, 4, 1, 0, 3].find(i => size * units[i].millimeters >= 1 && size * units[i].millimeters <= 300);
        unitBox.currentIndex = fitting ?? 0;
        open();
    }

    readonly property list<var> units: [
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
    title: fileCount > 1 ? qsTr("Which unit do these files use?") : qsTr("Which unit does this file use?")
    standardButtons: Dialog.Open | Dialog.Cancel
    onAccepted: chosen(units[unitBox.currentIndex].millimeters)
    onRejected: chosen(0)

    ColumnLayout {
        width: parent.width
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: dialog.fileCount > 1 ? qsTr("“%1” and others don't say (%2 files), and in millimeters they would be unusually small or large.").arg(dialog.fileName).arg(dialog.fileCount) : qsTr("“%1” doesn't say, and in millimeters it would be unusually small or large.").arg(dialog.fileName)
        }
        ComboBox {
            id: unitBox

            objectName: "unitBox"
            Layout.fillWidth: true
            Accessible.name: qsTr("Unit")
            model: dialog.units
            textRole: "text"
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
