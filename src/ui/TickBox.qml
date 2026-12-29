import QtQuick
import QtQuick.Controls

// A check box that looks like ChoiceButton.
CheckBox {
    id: control

    property alias tip: help.text
    // What to do first, if it is dimmed.
    property alias need: help.need

    Accessible.description: help.full

    HelpTip {
        id: help
    }

    indicator: Rectangle {
        x: control.mirrored ? control.width - width - control.rightPadding : control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        implicitWidth: 16
        implicitHeight: 16
        radius: 3
        opacity: control.enabled ? 1 : 0.4
        color: control.checked ? control.palette.highlight : control.palette.base
        border.color: control.checked || control.visualFocus ? control.palette.highlight : control.palette.placeholderText
        border.width: control.visualFocus && !control.checked ? 2 : 1

        // The two lines of a tick.
        Rectangle {
            x: 2.5
            y: 8.5
            visible: control.checked
            width: 6
            height: 2
            radius: 1
            rotation: 45
            antialiasing: true
            color: control.palette.highlightedText
        }
        Rectangle {
            x: 4.7
            y: 7
            visible: control.checked
            width: 10
            height: 2
            radius: 1
            rotation: -52
            antialiasing: true
            color: control.palette.highlightedText
        }
    }
}
