import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How far a face is moved.
Pane {
    id: bar

    required property FaceTool tool

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: distance.activeFocus

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    RowLayout {
        spacing: 8

        Label {
            text: qsTr("Move face")
            font.bold: true
        }
        FocusScope {
            id: distance

            visible: bar.tool.hasFace
            implicitWidth: field.implicitWidth
            implicitHeight: field.implicitHeight

            PlaneField {
                id: field

                text: qsTr("Distance")
                fieldName: "faceDistance"
                value: bar.tool.distance / UserSettings.unitMillimeters
                decimals: UserSettings.unitDecimals
                unit: UserSettings.unitName
                onEntered: number => bar.tool.distance = number * UserSettings.unitMillimeters
                onEscaped: bar.escaped()
            }
        }
        Label {
            id: message

            objectName: "faceHint"
            Layout.preferredWidth: 280
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: bar.tool.problem !== "" ? bar.tool.problem : bar.tool.hasFace ? qsTr("Drag the arrow, or type how far. Negative numbers push the face in.") : qsTr("Click a flat face.")
        }
        PushButton {
            objectName: "faceBack"
            focusPolicy: Qt.TabFocus
            text: bar.tool.hasFace ? qsTr("Back") : qsTr("Close")
            tip: bar.tool.hasFace ? qsTr("Goes back to choosing a face.") : ""
            onClicked: bar.tool.back()
        }
        PushButton {
            objectName: "faceApply"
            focusPolicy: Qt.TabFocus
            text: qsTr("Apply")
            need: message.text
            highlighted: true
            enabled: bar.tool.canApply
            onClicked: bar.tool.apply()
        }
    }
}
