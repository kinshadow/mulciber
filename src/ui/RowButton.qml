import QtQuick
import QtQuick.Controls

// A small button with a drawn picture, for a row of the list of objects.
ToolButton {
    id: button

    enum Picture {
        Eye,
        Lock
    }

    required property int picture
    // Whether the thing in the picture is so: seen, or locked.
    required property bool isOn
    required property color color

    implicitWidth: 24
    implicitHeight: 24
    padding: 0
    // The list has the keyboard, and the menus have the same commands.
    focusPolicy: Qt.NoFocus
    Accessible.name: ToolTip.text
    ToolTip.visible: hovered
    ToolTip.delay: 600

    onIsOnChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()

    contentItem: Item {
        Canvas {
            id: canvas

            anchors.centerIn: parent
            width: 16
            height: 16
            onPaint: {
                const context = getContext("2d");
                context.reset();
                context.strokeStyle = button.color;
                context.fillStyle = button.color;
                context.lineWidth = 1.5;
                if (button.picture === RowButton.Eye) {
                    context.beginPath();
                    context.moveTo(1, 8);
                    context.quadraticCurveTo(8, 0, 15, 8);
                    context.quadraticCurveTo(8, 16, 1, 8);
                    context.stroke();
                    context.beginPath();
                    context.arc(8, 8, 2.2, 0, 2 * Math.PI);
                    context.fill();
                    if (!button.isOn) {
                        context.beginPath();
                        context.moveTo(2, 14);
                        context.lineTo(14, 2);
                        context.stroke();
                    }
                } else {
                    context.fillRect(3, 7, 10, 7);
                    context.beginPath();
                    // An open one is turned to the side.
                    const left = button.isOn ? 5 : 8;
                    context.moveTo(left, 7);
                    context.lineTo(left, 5);
                    context.arc(left + 3, 5, 3, Math.PI, 0);
                    if (button.isOn)
                        context.lineTo(left + 6, 7);
                    context.stroke();
                }
            }
        }
    }
}
