import QtQuick

// A drawn picture for a row of the list of objects.
Canvas {
    id: canvas

    enum Picture {
        Eye,
        Lock,
        Bin,
        Exclamation,
        Outside
    }

    required property int picture
    // Whether the thing in the picture is so: seen, or locked.
    property bool isOn: true
    required property color color

    onPictureChanged: requestPaint()
    onIsOnChanged: requestPaint()
    onColorChanged: requestPaint()

    implicitWidth: 16
    implicitHeight: 16
    onPaint: {
        const context = getContext("2d");
        context.reset();
        context.scale(width / 16, height / 16);
        context.strokeStyle = color;
        context.fillStyle = color;
        context.lineWidth = 1.5;
        if (picture === RowPicture.Eye) {
            context.beginPath();
            context.moveTo(1, 8);
            context.quadraticCurveTo(8, 0, 15, 8);
            context.quadraticCurveTo(8, 16, 1, 8);
            context.stroke();
            context.beginPath();
            context.arc(8, 8, 2.2, 0, 2 * Math.PI);
            context.fill();
            if (!isOn) {
                context.beginPath();
                context.moveTo(2, 14);
                context.lineTo(14, 2);
                context.stroke();
            }
        } else if (picture === RowPicture.Bin) {
            context.strokeRect(4, 5, 8, 9);
            context.beginPath();
            for (const [x, top, endX, bottom] of [[2, 4, 14, 4], [6, 2, 10, 2], [6.7, 7, 6.7, 12], [9.3, 7, 9.3, 12]]) {
                context.moveTo(x, top);
                context.lineTo(endX, bottom);
            }
            context.stroke();
        } else if (picture === RowPicture.Exclamation) {
            context.fillRect(6.7, 2, 2.6, 7.5);
            context.fillRect(6.7, 11.4, 2.6, 2.6);
        } else if (picture === RowPicture.Outside) {
            // A box that sticks out over the end of a plate.
            context.fillRect(1, 11, 9, 2.5);
            context.lineWidth = 2;
            context.strokeRect(7, 3, 7, 6);
        } else {
            context.fillRect(3, 7, 10, 7);
            context.beginPath();
            // An open one is turned to the side.
            const left = isOn ? 5 : 8;
            context.moveTo(left, 7);
            context.lineTo(left, 5);
            context.arc(left + 3, 5, 3, Math.PI, 0);
            if (isOn)
                context.lineTo(left + 6, 7);
            context.stroke();
        }
    }
}
