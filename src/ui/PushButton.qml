import QtQuick
import QtQuick.Controls

// A button with a tooltip. tests/ui/tooltips_test.py finds those that need one and have none.
Button {
    id: control

    property alias tip: help.text
    // What to do first, if it is dimmed.
    property alias need: help.need
    property alias actionId: help.actionId
    property alias isQuiet: help.isQuiet

    Accessible.name: text
    Accessible.description: help.full

    HelpTip {
        id: help
    }
}
