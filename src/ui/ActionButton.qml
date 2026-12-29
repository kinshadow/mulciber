import QtQuick
import QtQuick.Controls

// A flat button. Its tooltip shows the input that does the same, if it is for an action of the table.
ToolButton {
    id: button

    property string actionId: ""
    property alias tip: help.text
    // What to do first, if it is dimmed.
    property alias need: help.need

    Accessible.description: help.full

    HelpTip {
        id: help

        actionId: button.actionId
    }
}
