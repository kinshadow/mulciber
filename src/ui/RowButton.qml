import QtQuick
import QtQuick.Controls

// A small button with a drawn picture, for a row of the list of objects.
ToolButton {
    id: button

    // A number from RowPicture.Picture.
    required property int picture
    // Whether the thing in the picture is so: seen, or locked.
    property bool isOn: true
    required property color color
    // What it does.
    required property string tip

    implicitWidth: 24
    implicitHeight: 24
    padding: 0
    // The list has the keyboard, and the menus have the same commands.
    focusPolicy: Qt.NoFocus
    Accessible.name: tip

    HelpTip {
        // It is all that says what the picture means.
        name: button.tip
    }

    contentItem: Item {
        RowPicture {
            anchors.centerIn: parent
            picture: button.picture
            isOn: button.isOn
            color: button.color
        }
    }
}
