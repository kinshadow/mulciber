import QtQuick
import QtQuick.Controls

// A button of the toolbar: a picture, and its name below. Its tooltip says what it does, the
// input that does the same, and what to do first if it can't be used now.
Item {
    id: root

    // Of the action, or another name that ToolIcon knows.
    required property string actionId
    required property string text
    // Whether it can be used, and what to do if not.
    property bool usable: true
    property string need: ""
    // True for something that is on or off. Then it stays pressed while it is on.
    property bool isToggle: false
    property bool isOn: false
    // A low one, with its name beside the picture.
    property bool isLow: false
    // Has only the picture, even if the others have their names.
    property bool isBare: false
    // How wide it is unless it is bare.
    readonly property real fullWidth: UserSettings.showToolNames ? nameLabel.implicitWidth + 34 : 28
    // Opens below the button, instead of doing something.
    property Menu menu: null

    readonly property bool showsName: UserSettings.showToolNames && !isBare
    readonly property bool hasFocus: button.activeFocus
    // What it does, in a sentence.
    readonly property string tip: Controls.toolTips[actionId] ?? ""
    readonly property alias hint: help.shown
    readonly property alias showsHint: help.isOpen

    signal chosen

    implicitWidth: isLow ? (isBare ? 28 : fullWidth) : showsName ? Math.max(50, nameLabel.implicitWidth + 10) : 36
    implicitHeight: isLow ? 28 : showsName ? 50 : 36

    // The button gets no pointer while it is dimmed.
    HoverHandler {
        id: hover
    }

    HelpTip {
        id: help

        text: root.tip
        name: root.showsName ? "" : root.text
        need: root.need
        usable: root.usable
        actionId: root.actionId
        isQuiet: root.menu?.visible ?? false
    }

    AbstractButton {
        id: button

        anchors.fill: parent
        enabled: root.usable
        focusPolicy: Qt.TabFocus
        checkable: root.isToggle
        checked: root.isOn
        text: root.text
        Accessible.name: root.text
        Accessible.description: help.full
        onClicked: {
            // What it stands for decides whether it is on.
            checked = Qt.binding(() => root.isOn);
            if (root.menu)
                root.menu.popup(root, 0, root.height);
            else
                root.chosen();
        }

        background: Rectangle {
            radius: 4
            color: {
                const highlight = button.palette.highlight;
                const strength = button.down || (root.menu?.visible ?? false) ? 0.35 : button.checked ? 0.25 : hover.hovered && root.usable ? 0.12 : 0;
                return Qt.rgba(highlight.r, highlight.g, highlight.b, strength);
            }
            border.width: button.visualFocus ? 2 : 1
            border.color: button.checked || button.visualFocus ? button.palette.highlight : "transparent"

            // So that the color isn't the only sign.
            Rectangle {
                objectName: "onMark"
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - 8
                height: 3
                radius: 1.5
                visible: button.checked
                color: button.palette.windowText
            }
        }

        contentItem: Item {
            opacity: root.usable ? 1 : 0.4

            ToolIcon {
                id: icon

                x: root.isLow ? 5 : (parent.width - width) / 2
                y: root.isLow || root.showsName ? 5 : 6
                width: root.isLow ? 18 : 24
                height: width
                name: root.actionId
                color: button.palette.windowText
                accent: button.palette.highlight
            }
            // It opens a menu.
            Label {
                anchors.left: icon.right
                anchors.verticalCenter: icon.verticalCenter
                visible: root.menu !== null
                font.pixelSize: 8
                text: "▼"
                Accessible.ignored: true
            }
            Label {
                id: nameLabel

                x: root.isLow ? icon.x + icon.width + 5 : (parent.width - width) / 2
                y: root.isLow ? (parent.height - height) / 2 : icon.y + icon.height + 1
                visible: root.showsName
                font.pixelSize: root.isLow ? 13 : 11
                text: root.text
                Accessible.ignored: true
            }
        }
    }
}
