import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A number of a plane, with its name and unit.
RowLayout {
    id: planeField

    property alias text: label.text
    property alias unit: unitLabel.text
    property alias value: field.value
    property alias decimals: field.decimals
    property alias fieldName: field.objectName

    signal entered(double number)

    // The user is done with the keyboard here.
    signal escaped

    spacing: 4

    Label {
        id: label
    }
    NumberField {
        id: field

        name: label.text
        value: 0
        onEntered: number => planeField.entered(number)
        onEscaped: planeField.escaped()
    }
    Label {
        id: unitLabel
    }
}
