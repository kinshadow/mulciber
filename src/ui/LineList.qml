import QtQuick
import QtQuick.Controls

// Short texts below each other. Scrolls if there are many.
ListView {
    id: list

    required property list<string> lines

    implicitWidth: 380
    implicitHeight: Math.min(contentHeight, 110)
    visible: lines.length > 0
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    model: lines

    ScrollBar.vertical: ScrollBar {}

    delegate: Label {
        required property string modelData

        width: ListView.view.width - 12
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        text: modelData
    }
}
