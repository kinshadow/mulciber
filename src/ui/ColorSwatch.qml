import QtQuick
import QtQuick.Controls

// One color to choose.
AbstractButton {
    id: swatch

    required property string name
    required property color color
    required property bool isCurrent
    // It stands for no color.
    property bool takesAway: false
    // Of a filament, or 0. Tells similar colors apart.
    property int number: 0

    readonly property color mark: takesAway ? palette.text : 0.3 * color.r + 0.59 * color.g + 0.11 * color.b > 0.55 ? "black" : "white"

    implicitWidth: 26
    implicitHeight: 26
    focusPolicy: Qt.TabFocus
    checkable: false
    Accessible.role: Accessible.RadioButton
    Accessible.name: name
    Accessible.checked: isCurrent
    ToolTip.visible: hovered
    ToolTip.delay: 500
    ToolTip.text: name

    contentItem: Item {
        Text {
            anchors.centerIn: parent
            visible: swatch.number > 0
            text: swatch.number
            font.pixelSize: 11
            font.bold: swatch.isCurrent
            font.underline: swatch.isCurrent
            color: swatch.mark
        }
        // The color isn't the only sign of what is chosen.
        Rectangle {
            anchors.centerIn: parent
            visible: swatch.isCurrent && swatch.number === 0
            width: 8
            height: 8
            radius: 4
            color: swatch.mark
        }
    }
    background: Rectangle {
        color: swatch.takesAway ? swatch.palette.base : swatch.color
        border.color: swatch.isCurrent || swatch.visualFocus ? swatch.palette.highlight : swatch.palette.placeholderText
        border.width: swatch.isCurrent || swatch.visualFocus ? 3 : 1
        radius: 3
        clip: true

        Rectangle {
            anchors.centerIn: parent
            visible: swatch.takesAway
            width: parent.width
            height: 2
            rotation: -45
            color: swatch.palette.text
        }
    }
}
