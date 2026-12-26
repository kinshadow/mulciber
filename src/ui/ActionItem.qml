import QtQuick
import QtQuick.Controls

// A menu item for an action of the table, which shows the input that does the same.
MenuItem {
    id: item

    required property string actionId

    readonly property string inputText: Controls.inputTexts[actionId] ?? ""

    rightPadding: inputLabel.text === "" ? 6 : inputLabel.implicitWidth + 30

    Label {
        id: inputLabel

        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        opacity: 0.7
        color: item.highlighted ? item.palette.highlightedText : item.palette.text
        text: item.inputText
        Accessible.ignored: true
    }

    Accessible.description: inputText
}
