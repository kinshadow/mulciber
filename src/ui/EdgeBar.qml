pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How edges are rounded or beveled.
Pane {
    id: bar

    required property EdgeTool tool

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    ButtonGroup {
        id: shapes
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Round Edges")
                font.bold: true
            }
            Repeater {
                model: [qsTr("Round"), qsTr("Bevel")]

                ChoiceButton {
                    required property int index
                    required property string modelData

                    objectName: index === 0 ? "edgeRound" : "edgeBevel"
                    focusPolicy: Qt.TabFocus
                    text: modelData
                    tip: [qsTr("Edges become part of a circle. Edges inside a corner are filled."), qsTr("Edges become flat. The size is what goes from each side.")][index]
                    checked: bar.tool.isBevel === (index === 1)
                    ButtonGroup.group: shapes
                    onToggled: bar.tool.isBevel = index === 1
                }
            }
            FocusScope {
                id: numbers

                implicitWidth: field.implicitWidth
                implicitHeight: field.implicitHeight

                PlaneField {
                    id: field

                    text: bar.tool.isBevel ? qsTr("Width") : qsTr("Radius")
                    fieldName: "edgeSize"
                    value: bar.tool.size / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.size = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
            PushButton {
                objectName: "edgeAll"
                focusPolicy: Qt.TabFocus
                text: qsTr("All Edges")
                tip: qsTr("Chooses all sharp edges of the object.")
                need: qsTr("Select an object, or click one of its edges.")
                enabled: bar.tool.canChooseAll
                onClicked: bar.tool.chooseAll()
            }
        }

        RowLayout {
            spacing: 8

            Label {
                id: message

                objectName: "edgeText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    if (bar.tool.isWorking)
                        return qsTr("Working…");
                    return bar.tool.hasEdges ? bar.tool.summary : qsTr("Click an edge, or a face to choose all edges around it.");
                }
            }
            PushButton {
                objectName: "edgeBack"
                focusPolicy: Qt.TabFocus
                text: bar.tool.hasEdges ? qsTr("Back") : qsTr("Close")
                tip: bar.tool.hasEdges ? qsTr("Lets go of all edges.") : ""
                onClicked: bar.tool.back()
            }
            PushButton {
                objectName: "edgeApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Apply")
                need: message.text
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}
