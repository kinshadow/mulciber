import QtQuick
import QtQuick.Controls

// A small button with a drawn picture, for a row of the list of objects.
ToolButton {
    id: button

    enum Picture {
        Eye,
        Lock,
        Bin
    }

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
                } else if (button.picture === RowButton.Bin) {
                    context.strokeRect(4, 5, 8, 9);
                    context.beginPath();
                    for (const [x, top, endX, bottom] of [[2, 4, 14, 4], [6, 2, 10, 2], [6.7, 7, 6.7, 12], [9.3, 7, 9.3, 12]]) {
                        context.moveTo(x, top);
                        context.lineTo(endX, bottom);
                    }
                    context.stroke();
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
