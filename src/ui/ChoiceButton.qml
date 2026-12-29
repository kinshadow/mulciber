import QtQuick
import QtQuick.Controls

// A radio button. That of the style is hard to read in dark mode: gray on gray.
RadioButton {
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
        radius: 8
        opacity: control.enabled ? 1 : 0.4
        color: control.checked ? control.palette.highlight : control.palette.base
        border.color: control.checked || control.visualFocus ? control.palette.highlight : control.palette.placeholderText
        border.width: control.visualFocus && !control.checked ? 2 : 1

        Rectangle {
            anchors.centerIn: parent
            visible: control.checked
            width: 8
            height: 8
            radius: 4
            color: control.palette.highlightedText
        }
    }
}
