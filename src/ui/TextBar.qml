import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shown until a face for the text is clicked.
Pane {
    id: bar

    required property TextTool tool

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    RowLayout {
        spacing: 8

        Label {
            text: qsTr("Text on a face")
            font.bold: true
        }
        Label {
            objectName: "textHint"
            Layout.maximumWidth: 320
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: bar.tool.problem !== "" ? bar.tool.problem : qsTr("Click a flat face, and type.")
        }
        ChoiceButton {
            objectName: "textRaised"
            focusPolicy: Qt.TabFocus
            text: qsTr("Raised")
            tip: qsTr("The text stands out from the face.")
            checked: !bar.tool.cuts
            onToggled: bar.tool.cuts = false
        }
        ChoiceButton {
            objectName: "textCut"
            focusPolicy: Qt.TabFocus
            text: qsTr("Cut in")
            tip: qsTr("The text goes into the face.")
            checked: bar.tool.cuts
            onToggled: bar.tool.cuts = true
        }
        PushButton {
            objectName: "closeTextBar"
            focusPolicy: Qt.TabFocus
            text: qsTr("Close")
            onClicked: bar.tool.isActive = false
        }
    }
}
