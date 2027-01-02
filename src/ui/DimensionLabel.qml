import QtQuick
import QtQuick.Controls

// What a measurement that was kept says, in the middle of its line.
Control {
    id: label

    required property int index
    required property string text
    required property real spotX
    required property real spotY
    // Its place among all dimensions.
    required property int axis

    property color lineColor: "black"
    property bool canRemove: false

    signal removed

    x: spotX - width / 2
    y: spotY - height / 2
    padding: 2
    leftPadding: 4
    rightPadding: 4

    background: Rectangle {
        color: label.palette.window
        border.color: label.lineColor
        radius: 3
    }

    contentItem: Row {
        spacing: 2

        Label {
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: label.text
        }
        PushButton {
            objectName: "dimensionRemove" + label.index
            visible: label.canRemove
            flat: true
            padding: 0
            implicitWidth: 20
            implicitHeight: 20
            text: "✕"
            tip: qsTr("Removes this dimension.")
            Accessible.name: tip
            onClicked: label.removed()
        }
    }
}
